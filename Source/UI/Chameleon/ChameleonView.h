#pragma once

#include "Engine/AudioEngine.h"
#include "Engine/Chameleon/Chameleon.h"

namespace valley::chameleon::ui
{
    /** La vista pequeña de Chameleon para la fila de dispositivos: la onda o el teclado, y los mandos principales. */
    std::unique_ptr<juce::Component> createRackView (AudioEngine&, Chameleon&);
}
