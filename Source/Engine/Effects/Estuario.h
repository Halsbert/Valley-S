#pragma once
#include "Engine/ClipAudio.h"

namespace valley::fx
{
    // Interfaz de edición en el hilo de mensajes. La forma de onda es la fuente sin recortar.
    struct ImpulseEditor
    {
        virtual ~ImpulseEditor() = default;
        virtual bool setImpulse (const AudioPiece&, juce::String& error) = 0;
        virtual void editImpulse (float start, float end, bool reverse) = 0;
        virtual void resetImpulse() = 0;
        virtual void audition() = 0;

        juce::String label;
        double duration = 0;
        float begin = 0, end = 1;
        bool reversed = false, missing = false;
        std::array<float, 768> peaks {}, peaksR {};

        // El análisis se calcula en la vista. Solo se publica audio húmedo.
        std::array<std::atomic<float>, 2048> trace {};
        std::atomic<unsigned> cursor { 0 };
        std::atomic<float> meter[2] {};
        std::atomic<float> traceRate { 48000 };
    };
}
