#pragma once

#include "Common.h"

namespace valley
{
    /** Volumen percibido (ITU-R BS.1770-4 / EBU R128) y pico real de un audio. */
    struct LoudnessInfo
    {
        bool valid = false;
        double integratedLufs = -70.0;   // volumen integrado (LUFS)
        double truePeakDb = -200.0;      // pico real, con sobremuestreo 4x (dBTP)
        double samplePeakDb = -200.0;    // pico de muestra (dBFS)

        juce::String describe() const;   // «-14,0 LUFS · pico real -1,0 dBTP»
    };

    /**
        Mide un archivo de audio por partes (no lo carga entero): filtro K, bloques de 400 ms con
        solapamiento del 75 %, puerta absoluta de -70 LUFS y relativa de -10 LU. El pico real se
        mide con sobremuestreo 4x de fase lineal.
    */
    LoudnessInfo measureLoudness (const juce::File&, std::atomic<bool>* shouldStop = nullptr,
                                  std::atomic<float>* progress = nullptr);

    /**
        Escribe un WAV a partir de otro (normalmente el render en coma flotante): aplica una ganancia
        y, al bajar a 16 o 24 bits, dither TPDF (ruido triangular de 1 LSB: sin distorsión de
        cuantización). Devuelve el error (vacío si fue bien).
    */
    juce::String writeWithGain (const juce::File& source, const juce::File& dest, int bitDepth, float gain,
                                std::atomic<bool>* shouldStop = nullptr, std::atomic<float>* progress = nullptr);
}
