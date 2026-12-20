cmake_minimum_required(VERSION 3.22)

project(ValleyS VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Runtime estático en Windows: el .exe funciona sin instalar nada más
if (MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

set_property(GLOBAL PROPERTY USE_FOLDERS YES)

# JUCE y Tracktion Engine (submódulo en libs/tracktion_engine)
set(TE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/libs/tracktion_engine")

if (NOT EXISTS "${TE_DIR}/modules/juce/CMakeLists.txt")
    message(FATAL_ERROR
        "No encuentro JUCE dentro de libs/tracktion_engine.\n"
        "Ejecuta: git submodule update --init --recursive")
endif()

# Modos de warp propios: pequeños cambios sobre Tracktion (ver cmake/PatchTracktion.cmake)
include(cmake/PatchTracktion.cmake)
valley_patch_tracktion("${TE_DIR}")

add_subdirectory("${TE_DIR}/modules/juce" juce_build)
add_subdirectory("${TE_DIR}/modules" tracktion_build)

juce_add_gui_app(ValleyS
    PRODUCT_NAME "Valley S"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Resources/Icon/ValleyS-icon.png"
    COMPANY_NAME "Halsbert"
    BUNDLE_ID "com.halsbert.valleys"
    VERSION ${PROJECT_VERSION}
    MICROPHONE_PERMISSION_ENABLED TRUE
    NEEDS_CURL FALSE
    NEEDS_WEB_BROWSER FALSE)

juce_generate_juce_header(ValleyS)

target_sources(ValleyS PRIVATE
    Source/Main.cpp
    Source/Engine/AudioEngine.cpp
    Source/Engine/AudioDeviceHelper.cpp
    Source/Engine/MidiFunctions.cpp
    Source/Engine/Exporter.cpp
    Source/Engine/SelfTest.cpp
    Source/Engine/Stretch/StretchCommon.cpp
    Source/Engine/Stretch/ComplexPro.cpp
    Source/Engine/Stretch/Beats.cpp
    Source/Engine/Stretch/Texture.cpp
    Source/Engine/Effects/Effects.cpp
    Source/Engine/Comping.cpp
    Source/Engine/Routing.cpp
    Source/Engine/Benchmark.cpp
    Source/Engine/VirtualDevice.cpp
    Source/Engine/StressTest.cpp
    Source/Engine/Loudness.cpp
    Source/Engine/Stretch/Transients.cpp
    Source/Engine/Stretch/Bench.cpp
    Source/UI/MainComponent.cpp
    Source/UI/TransportBar.cpp
    Source/UI/TrackArea.cpp
    Source/UI/DevicePanel.cpp
    Source/UI/PianoRoll.cpp
    Source/UI/ExportWindow.cpp
    Source/UI/CpuMonitor.cpp
    Source/UI/AudioClipEditor.cpp
    Source/UI/AudioSettingsWindow.cpp
    Source/UI/DeviceRack.cpp
    Source/UI/MixerView.cpp
    Source/UI/PluginWindow.cpp
    Source/UI/NativeWindows.cpp
    Source/UI/TrackAreaComp.cpp
    Source/UI/TrackAreaRouting.cpp
    Source/UI/TrackAreaMaster.cpp
    Source/UI/Panels.cpp)

target_include_directories(ValleyS PRIVATE Source)

target_compile_definitions(ValleyS PRIVATE
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:ValleyS,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:ValleyS,JUCE_VERSION>"
    JUCE_USE_CURL=0
    JUCE_WEB_BROWSER=0
    JUCE_MODAL_LOOPS_PERMITTED=1
    JUCE_STRICT_REFCOUNTEDPOINTER=1
    JUCE_PLUGINHOST_VST3=1
    JUCE_PLUGINHOST_AU=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    TRACKTION_ENABLE_TIMESTRETCH_SOUNDTOUCH=1
    TRACKTION_ENABLE_TIMESTRETCH_SIGNALSMITH=1
    $<$<PLATFORM_ID:Linux>:JUCE_JACK=1>)

# Fuentes de la interfaz (Inter y JetBrains Mono, licencia OFL) y logo
juce_add_binary_data(ValleySData SOURCES
    Resources/Fonts/Inter-Regular.ttf
    Resources/Fonts/Inter-SemiBold.ttf
    Resources/Fonts/JetBrainsMono-Regular.ttf)

target_link_libraries(ValleyS PRIVATE
    ValleySData
    tracktion::tracktion_core
    tracktion::tracktion_engine
    tracktion::tracktion_graph
    juce::juce_audio_devices
    juce::juce_audio_processors
    juce::juce_audio_utils
    juce::juce_recommended_config_flags)

if (MSVC)
    # Los textos en español (acentos, ñ) están en UTF-8
    target_compile_options(ValleyS PRIVATE /utf-8 /bigobj)

    # Símbolos (Valley S.pdb) también en Release: el informe de fallos da nombres de funciones.
    # /PDBSTRIPPED deja además una copia pequeña solo con los nombres, que es la que se reparte.
    target_compile_options(ValleyS PRIVATE "$<$<CONFIG:Release>:/Zi>")
    target_link_options(ValleyS PRIVATE
        "$<$<CONFIG:Release>:/DEBUG;/OPT:REF;/OPT:ICF;/PDBSTRIPPED:${CMAKE_BINARY_DIR}/ValleyS-public.pdb>")

    # Guardia de plugins (VALLEY_PLUGIN_GUARD): si un plugin falla dentro de su proceso de audio, al salir
    # de él se deben liberar los cerrojos de JUCE que tenía cogidos. Con /EHa, los destructores de
    # esas funciones se ejecutan también en un fallo de Windows (SEH). Solo en el código que envuelve
    # a los plugins, para no frenar el resto.
    set_source_files_properties(
        "${TE_DIR}/modules/juce/modules/juce_audio_processors/juce_audio_processors.cpp"
        "${TE_DIR}/modules/juce/modules/juce_audio_processors_headless/juce_audio_processors_headless.cpp"
        PROPERTIES COMPILE_OPTIONS "/EHa")
endif()

# Codificador de MP3 (LAME). En Windows lo instala vcpkg en la compilación de GitHub.
find_path(LAME_INCLUDE_DIR lame/lame.h)
find_library(LAME_LIBRARY NAMES mp3lame libmp3lame libmp3lame-static mp3lame-static)
find_library(MPGHIP_LIBRARY NAMES mpghip-static libmpghip-static mpghip)   # decodificador que necesita LAME estático en Windows

if (LAME_INCLUDE_DIR AND LAME_LIBRARY)
    message(STATUS "MP3: LAME encontrado (${LAME_LIBRARY})")
    target_include_directories(ValleyS PRIVATE "${LAME_INCLUDE_DIR}")
    target_link_libraries(ValleyS PRIVATE "${LAME_LIBRARY}")

    if (MPGHIP_LIBRARY)
        target_link_libraries(ValleyS PRIVATE "${MPGHIP_LIBRARY}")
    endif()
    target_compile_definitions(ValleyS PRIVATE VALLEY_HAS_LAME=1)
else()
    message(STATUS "MP3: LAME no encontrado, la exportación a MP3 estará desactivada")
endif()

if (CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_link_libraries(ValleyS PRIVATE "-latomic")
endif()

# Plugin VST3 de prueba (solo para la autoprueba: busca, carga y compensa su latencia)
option(VALLEY_BUILD_TEST_PLUGIN "Compilar el plugin VST3 de prueba" ON)

if (VALLEY_BUILD_TEST_PLUGIN)
    juce_add_plugin(ValleyTestPlugin
        PRODUCT_NAME "Valley Test Gain"
        COMPANY_NAME "Halsbert"
        PLUGIN_MANUFACTURER_CODE Hlsb
        PLUGIN_CODE VsTg
        FORMATS VST3
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT FALSE
        COPY_PLUGIN_AFTER_BUILD FALSE)

    target_sources(ValleyTestPlugin PRIVATE Tests/TestPlugin/TestPlugin.cpp)
    target_compile_definitions(ValleyTestPlugin PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
    target_link_libraries(ValleyTestPlugin PRIVATE juce::juce_audio_utils juce::juce_recommended_config_flags)

    if (MSVC)
        target_compile_options(ValleyTestPlugin PRIVATE /utf-8)
    endif()
endif()
