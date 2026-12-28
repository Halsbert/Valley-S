#pragma once

#include "Engine/AudioEngine.h"
#include "Engine/Origin2/Origin2.h"

namespace valley::origin2::ui
{
    /** Capturas de la ventana con tres notas sonando: las tres páginas a cada escala, el arrastre de un origen y la vista de la fila. */
    void captureWindow (AudioEngine&, Origin2&, const juce::var& options, const juce::File& folder, std::function<void (const juce::String& name, double ms)> report);
}
