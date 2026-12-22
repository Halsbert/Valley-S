#pragma once

#include "GrilloEngine.h"

// Análisis de las muestras (lo que necesita el motor: tono, tabla de ondas y armónicos) y las muestras de
// fábrica, que se sintetizan igual que en el original.
namespace valley::grillo
{
    struct Pitch { double hz = 0, confidence = 0; };

    Pitch findPitch (const float* x, int n, double sampleRate);
    /** Rellena la tabla de ondas y los armónicos. */
    void analyse (Sample&);

    struct FactorySample
    {
        const char *key, *name;
        std::vector<float> left, right;                 // right vacío: mono
    };

    constexpr double factorySampleRate = 44100;
    std::vector<FactorySample> makeFactorySamples();
}
