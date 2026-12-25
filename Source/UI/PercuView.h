#pragma once

#include "Engine/AudioEngine.h"

namespace valley
{
    namespace percu { class Percuspin; }

    /** Percuspín en la fila de dispositivos: la pantalla con el puercoespín y el sonido del pad elegido, los 8 pads
        (clic: elegir y tocar; se les puede soltar audio encima) y botones para cambiar de kit y abrir la interfaz completa. */
    std::unique_ptr<juce::Component> createPercuView (AudioEngine&, percu::Percuspin&);
}
