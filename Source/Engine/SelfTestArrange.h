#pragma once

#include "AudioEngine.h"

namespace valley
{
    using SelfTestCheck = std::function<void (bool ok, const juce::String& what)>;

    /** Autoprueba: arrastrar pistas (orden y Track Stacks), en el motor y con el ratón sobre las cabeceras. */
    void runTrackDragTests (AudioEngine&, const juce::File& folder, const SelfTestCheck&);
}
