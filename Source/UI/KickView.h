#pragma once

#include "Engine/AudioEngine.h"

namespace valley
{
    namespace kick { class Kickopotamus; }

    /** Kickopotamus en la fila de dispositivos: la pantalla de Bombo con el hipopótamo, el bombo que suena
        y botones para cambiar de preset, tocar en otras notas (TECLADO) y abrir la interfaz completa. */
    std::unique_ptr<juce::Component> createKickView (AudioEngine&, kick::Kickopotamus&);
}
