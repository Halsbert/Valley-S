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

    /** Lo que se calcula al añadir un audio a la biblioteca, además de lo que usa el motor (AN.analyze del original):
        cortes, tempo, tonalidad y a qué categoría pertenece. */
    struct Analysis
    {
        double bpm = 0;                                 // 0: no se sabe
        int keyRoot = -1;                               // -1: no se sabe
        bool keyMinor = false;
        double keyConfidence = 0;
        std::vector<double> slices;                     // de 0 a 1
        int root = 60, cents = 0;
        double dur = 0, rms = 0, peak = 0, centroid = 0, flatness = 0, zcr = 0, attack = 0, mx = 0, my = 0;
        std::string category;
        std::vector<float> mini;                        // 64 pares de mínimo y máximo, para el dibujo
    };

    Analysis analyseForLibrary (const Sample&);

    struct FactorySample
    {
        const char *key, *name;
        std::vector<float> left, right;                 // right vacío: mono
    };

    constexpr double factorySampleRate = 44100;
    std::vector<FactorySample> makeFactorySamples();
}
