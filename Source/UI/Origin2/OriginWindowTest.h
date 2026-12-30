#pragma once

#include "Engine/AudioEngine.h"
#include "Engine/Origin2/Origin2.h"

namespace valley::origin2::ui
{
    /** Capturas de la ventana con tres notas sonando: las tres páginas a cada escala, el arrastre de un origen y la vista de la fila. */
    void captureWindow (AudioEngine&, Origin2&, const juce::var& options, const juce::File& folder, std::function<void (const juce::String& name, double ms)> report);

    /** Los gestos de la ventana con un ratón simulado: arrastrar un LFO hasta un mando, ajustar el aro, escribir valores, deshacer, teclado y contraste. */
    void checkWindow (AudioEngine&, te::AudioTrack&, const juce::File& folder, const std::function<void (bool ok, const juce::String& what)>& say);

    /** Los efectos metidos en la cadena, desde la página FX (OriginInsertTest.cpp). tester: un VST3 de prueba, si lo hay. */
    void checkInserts (AudioEngine&, te::AudioTrack&, const juce::PluginDescription& tester, const juce::File& folder, const std::function<void (bool ok, const juce::String& what)>& say);
}
