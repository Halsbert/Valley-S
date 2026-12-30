#pragma once

#include "AudioEngine.h"

namespace valley
{
    using SelfTestCheck = std::function<void (bool ok, const juce::String& what)>;

    /** Autoprueba: arrastrar pistas (orden y Track Stacks), en el motor y con el ratón sobre las cabeceras. */
    void runTrackDragTests (AudioEngine&, const juce::File& folder, const SelfTestCheck&);

    /** Autoprueba: fundidos y crossfades (lo que suena, límites, deshacer, guardar) y sus gestos con el ratón. */
    void runFadeTests (AudioEngine&, const juce::File& folder, const SelfTestCheck&);

    /** Autoprueba: el modo de warp Tones y los mandos de cada modo en el panel del clip. */
    void runWarpTests (AudioEngine&, const juce::File& folder, const SelfTestCheck&);

    /** Autoprueba: dividir (Ctrl+E) y unir (Ctrl+J) clips, con el ratón y las teclas. */
    void runCutTests (AudioEngine&, const juce::File& folder, const SelfTestCheck&);

    /** Autoprueba: Topobajo (afinación, caída, picos, clics, tamaño de bloque, reposo y guardar). */
    void runTopobajoTests (AudioEngine&, const juce::File& folder, const SelfTestCheck&);

    /** Autoprueba: Grillo como instrumento (suena como su motor, sigue a Valley, se guarda, se deshace y se automatiza). */
    void runGrilloTests (AudioEngine&, const juce::File& folder, const SelfTestCheck&);

    /** Autoprueba: Suricaja como instrumento (golpes exactos con su nivel y variante, CORTAR, TECLADO, guardar). */
    void runCajaTests (AudioEngine&, const juce::File& folder, const SelfTestCheck&);

    /** Autoprueba: Percuspín como instrumento (pads, cortes, mezcla, bucle, cálculo en segundo plano, guardar). */
    void runPercuTests (AudioEngine&, const juce::File& folder, const SelfTestCheck&);

    /** Autoprueba: Granite (los parámetros de Granulator III, su motor medido, la muestra y Capturar). */
    void runGraniteTests (AudioEngine&, const juce::File& folder, const SelfTestCheck&);

    /** Autoprueba: Chameleon (muestras, carpetas, guardar, exportar y su ventana). */
    void runChameleonTests (AudioEngine&, const juce::File& folder, const SelfTestCheck&);

    /** Autoprueba: ORIGIN (parámetros, presets, A/B, deshacer, guardar, exportar, notas) y los gestos de su ventana. */
    void runOrigin2Tests (AudioEngine&, const juce::File& folder, const SelfTestCheck&);

    /** Autoprueba: los efectos de la biblioteca metidos en la cadena de ORIGIN (sonido, matriz, presets, un VST3, exportar) y su página. */
    void runInsertTests (AudioEngine&, const juce::File& folder, const SelfTestCheck&);

    /** El VST3 de prueba que diga VALLEY_TEST_VST3 («Valley Test Gain»), o nada (sin nombre). */
    juce::PluginDescription findTestPlugin (AudioEngine&);

    /** Autoprueba: audio del arreglo en Kickopotamus, Suricaja, Percuspín y Grillo (el trozo, cómo suena, guardar, deshacer). */
    void runSampleTests (AudioEngine&, const juce::File& folder, const SelfTestCheck&);

    /** Autoprueba: lo mismo con el ratón, en la ventana principal (se ve un momento) y en las de los instrumentos. */
    void runDropTests (AudioEngine&, const juce::File& folder, const SelfTestCheck&);

    /** Autoprueba: manejar la ventana (elegir el máster y sus efectos, biblioteca, teclado del ordenador, renombrar). */
    void runUseTests (AudioEngine&, const juce::File& folder, const SelfTestCheck&);

    /** Autoprueba: las caras propias de los efectos. */
    void runFaceTests (AudioEngine&, const juce::File& folder, const SelfTestCheck&);
}
