# Valley S. · pequeños cambios sobre Tracktion Engine para los modos de warp propios
# (Beats, Texture y Complex Pro). Se aplican al configurar; si ya están, no hace nada.
#
# - tracktion_WaveNode.cpp: cuando el clip usa un modo propio, el audio pasa por un
#   lector de Valley S. (Source/Engine/Stretch/TracktionStretchHook.h) que hace en un
#   solo paso el warp, el tempo y el tono.
# - tracktion_TimeStretch.h/.cpp: las opciones de estiramiento del clip llevan un texto
#   más con los ajustes del modo (Preservar, Grano, Formantes…).

function(valley_replace var old new what)
    string(FIND "${${var}}" "${old}" pos)

    if (pos EQUAL -1)
        message(FATAL_ERROR "Valley S.: no encuentro en Tracktion el sitio para «${what}». ¿Ha cambiado la versión de Tracktion?")
    endif()

    string(REPLACE "${old}" "${new}" result "${${var}}")
    set(${var} "${result}" PARENT_SCOPE)
endfunction()

# Versión de Tracktion fijada (commit del submódulo libs/tracktion_engine). Los parches de abajo
# están probados SOLO con esta versión. Para actualizar Tracktion: ver docs/TRACKTION.md.
set(VALLEY_TRACKTION_COMMIT "a0d03c5d7f2c6c24c7c25f6e8ead39e7cccf2d99")
option(VALLEY_ALLOW_OTHER_TRACKTION "Permitir compilar con otra versión de Tracktion (bajo tu responsabilidad)" OFF)

function(valley_check_tracktion_version te_dir)
    execute_process(COMMAND git rev-parse HEAD
                    WORKING_DIRECTORY "${te_dir}"
                    OUTPUT_VARIABLE head OUTPUT_STRIP_TRAILING_WHITESPACE
                    RESULT_VARIABLE r ERROR_QUIET)

    if (NOT r EQUAL 0)
        message(WARNING "Valley S.: no puedo leer la versión de Tracktion (¿sin git?). Se espera ${VALLEY_TRACKTION_COMMIT}.")
    elseif (NOT head STREQUAL VALLEY_TRACKTION_COMMIT)
        if (VALLEY_ALLOW_OTHER_TRACKTION)
            message(WARNING "Valley S.: Tracktion está en ${head}, no en la versión fijada ${VALLEY_TRACKTION_COMMIT}.")
        else()
            message(FATAL_ERROR "Valley S.: Tracktion está en ${head}, pero la versión fijada es ${VALLEY_TRACKTION_COMMIT}.\n"
                                "Ejecuta «git submodule update --init --recursive» o, si actualizas Tracktion a propósito, "
                                "sigue docs/TRACKTION.md (o configura con -DVALLEY_ALLOW_OTHER_TRACKTION=ON).")
        endif()
    else()
        message(STATUS "Valley S.: Tracktion en la versión fijada ${head}")
    endif()
endfunction()

function(valley_patch_tracktion te_dir)
    valley_check_tracktion_version("${te_dir}")
    #==========================================================================
    set(f "${te_dir}/modules/tracktion_engine/playback/graph/tracktion_WaveNode.cpp")
    file(READ "${f}" c)

    # Un parche de una versión anterior: se recupera el original y se vuelve a aplicar
    if (c MATCHES "VALLEY_STRETCH_HOOK" AND NOT c MATCHES "VALLEY_STRETCH_HOOK 2")
        execute_process(COMMAND git checkout -- playback/graph/tracktion_WaveNode.cpp
                        WORKING_DIRECTORY "${te_dir}/modules/tracktion_engine"
                        RESULT_VARIABLE restored)

        if (NOT restored EQUAL 0)
            message(FATAL_ERROR "Valley S.: no puedo restaurar tracktion_WaveNode.cpp para actualizar el parche (git checkout en libs/tracktion_engine).")
        endif()

        file(READ "${f}" c)
    endif()

    if (NOT c MATCHES "VALLEY_STRETCH_HOOK")
        string(REPLACE "\r\n" "\n" c "${c}")

        valley_replace(c [=[#ifndef REPLACE_ELASTIQUE_WITH_DIRECT_MODE
 #define REPLACE_ELASTIQUE_WITH_DIRECT_MODE 1
#endif
]=] [=[#ifndef REPLACE_ELASTIQUE_WITH_DIRECT_MODE
 #define REPLACE_ELASTIQUE_WITH_DIRECT_MODE 1
#endif

// Valley S.: modos de warp propios (Beats, Texture, Complex Pro)
#if __has_include("Engine/Stretch/TracktionStretchHook.h")
 #include "Engine/Stretch/StretchCommon.h"
 #define VALLEY_STRETCH_HOOK 2
#endif
]=] "cabecera")

        valley_replace(c [=[//==============================================================================
class PitchAdjustReader final   : public SingleInputAudioReader]=] [=[#if VALLEY_STRETCH_HOOK
 #include "Engine/Stretch/TracktionStretchHook.h"
#endif

//==============================================================================
class PitchAdjustReader final   : public SingleInputAudioReader]=] "lector propio")

        valley_replace(c [=[    std::unique_ptr<AudioReader> loopReader;

    if (warpMap)
    {]=] [=[    // Valley S.: un solo paso hace warp, tempo y tono (TracktionStretchHook.h)
    std::unique_ptr<TimeStretchReaderBase> valleyStretch;

   #if VALLEY_STRETCH_HOOK
    if (::valley::stretch::isCustomMode (static_cast<int> (timeStretcherMode)))
        valleyStretch = makeValleyStretchReader (std::move (audioFileCacheReader), warpMap, loopSectionTime,
                                                 loopSectionBeats, outputSampleRate, static_cast<int> (timeStretcherMode),
                                                 elastiqueProOptions, audioFile, fileTempoSequence,
                                                 isOfflineRender, resamplerReader);
   #endif

    std::unique_ptr<AudioReader> loopReader;

    if (valleyStretch)
    {
    }
    else if (warpMap)
    {]=] "creación del lector")

        valley_replace(c [=[    if (resamplingQuality == ResamplingQuality::lagrange)
        resamplerAudioReader    = std::make_unique<LagrangeResamplerReader> (std::move (loopReader), outputSampleRate);]=] [=[    if (valleyStretch)
        ;
    else if (resamplingQuality == ResamplingQuality::lagrange)
        resamplerAudioReader    = std::make_unique<LagrangeResamplerReader> (std::move (loopReader), outputSampleRate);]=] "remuestreo")

        valley_replace(c [=[    resamplerReader = resamplerAudioReader.get();
    std::unique_ptr<TimeStretchReaderBase> timeStretchReader;

    if (! timestretchDisabled)
    {]=] [=[    if (! valleyStretch)
        resamplerReader = resamplerAudioReader.get();

    std::unique_ptr<TimeStretchReaderBase> timeStretchReader;

    if (valleyStretch)
    {
        timeStretchReader = std::move (valleyStretch);
    }
    else if (! timestretchDisabled)
    {]=] "estirado")

        file(WRITE "${f}" "${c}")
        message(STATUS "Valley S.: parche aplicado a tracktion_WaveNode.cpp")
    endif()

    #==========================================================================
    set(f "${te_dir}/modules/tracktion_engine/timestretch/tracktion_TimeStretch.h")
    file(READ "${f}" c)

    if (NOT c MATCHES "Valley S\\.")
        string(REPLACE "\r\n" "\n" c "${c}")
        valley_replace(c [=[        int envelopeOrder = 64;             /**< Sets a spectral envelope shift factor. */]=] [=[        int envelopeOrder = 64;             /**< Sets a spectral envelope shift factor. */
        juce::String custom;                /**< Valley S.: ajustes de los modos de warp propios. */]=] "opciones")
        file(WRITE "${f}" "${c}")
        message(STATUS "Valley S.: parche aplicado a tracktion_TimeStretch.h")
    endif()

    set(f "${te_dir}/modules/tracktion_engine/timestretch/tracktion_TimeStretch.cpp")
    file(READ "${f}" c)

    if (NOT c MATCHES "Valley S\\.")
        string(REPLACE "\r\n" "\n" c "${c}")
        valley_replace(c [=[    if (string.startsWith ("1/"))]=] [=[    if (string.startsWith ("1/") || string.startsWith ("2/"))   // 2/: Valley S. (con ajustes propios)]=] "versión de opciones")
        valley_replace(c [=[        if (tokens.size() == 5)]=] [=[        if (tokens.size() == 5 || tokens.size() == 6)]=] "número de opciones")
        valley_replace(c [=[            envelopeOrder        = tokens[4].getIntValue();
            return;]=] [=[            envelopeOrder        = tokens[4].getIntValue();
            custom               = tokens[5];
            return;]=] "lectura de opciones")
        valley_replace(c [=[    return juce::String::formatted ("1/%d/%d/%d/%d",
                                    midSideStereo        ? 1 : 0,
                                    syncTimeStrPitchShft ? 1 : 0,
                                    preserveFormants     ? 1 : 0,
                                    envelopeOrder);]=] [=[    return juce::String (custom.isEmpty() ? "1/" : "2/")
             + juce::String::formatted ("%d/%d/%d/%d",
                                        midSideStereo        ? 1 : 0,
                                        syncTimeStrPitchShft ? 1 : 0,
                                        preserveFormants     ? 1 : 0,
                                        envelopeOrder)
             + (custom.isEmpty() ? juce::String() : "/" + custom);]=] "escritura de opciones")
        valley_replace(c [=[        && envelopeOrder        == other.envelopeOrder;]=] [=[        && envelopeOrder        == other.envelopeOrder
        && custom               == other.custom;]=] "comparación de opciones")
        file(WRITE "${f}" "${c}")
        message(STATUS "Valley S.: parche aplicado a tracktion_TimeStretch.cpp")
    endif()
endfunction()
