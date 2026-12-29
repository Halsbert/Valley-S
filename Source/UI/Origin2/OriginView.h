#pragma once

#include "Engine/AudioEngine.h"
#include "Engine/Origin2/Origin2.h"

namespace valley::origin2::ui
{
    /** La vista pequeña de ORIGIN para la fila de dispositivos: preset, curva del filtro y macros. */
    std::unique_ptr<juce::Component> createRackView (AudioEngine&, Origin2&);
}
