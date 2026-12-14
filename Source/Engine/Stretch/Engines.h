#pragma once

#include "StretchCommon.h"

namespace valley::stretch
{
    std::unique_ptr<Engine> makeComplexProEngine();
    std::unique_ptr<Engine> makeBeatsEngine();
    std::unique_ptr<Engine> makeTextureEngine();

    /** Tamaño de FFT de Complex Pro para una frecuencia de muestreo (~46 ms). */
    int complexProFftSize (double sampleRate);
}
