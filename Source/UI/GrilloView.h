#pragma once

#include "Engine/AudioEngine.h"

namespace valley
{
    namespace grillo { class Grillo; }

    /** Grillo en la fila de dispositivos: su pantalla, los 16 sonidos con sus pasos, los patrones con la cadena, los
        ocho mandos más usados del sonido elegido y el botón que abre la interfaz completa. */
    std::unique_ptr<juce::Component> createGrilloView (AudioEngine&, grillo::Grillo&);
}
