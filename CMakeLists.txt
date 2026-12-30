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

# Interfaz de Kickopotamus: la página de Bombo dentro de Valley S. Usa WebView2 (Edge) en Windows y
# WebKitGTK en Linux. Si no están para compilar, Kickopotamus funciona igual, sin su ventana.
option(VALLEY_KICK_WEBVIEW "Ventana de Kickopotamus (la interfaz de Bombo)" ON)
set(VALLEY_WEBVIEW FALSE)

if (VALLEY_KICK_WEBVIEW)
    if (WIN32)
        list(APPEND CMAKE_MODULE_PATH "${TE_DIR}/modules/juce/extras/Build/CMake")
        find_package(WebView2 QUIET)

        if (WebView2_FOUND)
            set(VALLEY_WEBVIEW TRUE)
        endif()
    elseif (CMAKE_SYSTEM_NAME STREQUAL "Linux")
        find_package(PkgConfig QUIET)

        if (PkgConfig_FOUND)
            pkg_check_modules(VALLEY_WEBKIT QUIET webkit2gtk-4.1)

            if (NOT VALLEY_WEBKIT_FOUND)
                pkg_check_modules(VALLEY_WEBKIT QUIET webkit2gtk-4.0)
            endif()

            if (VALLEY_WEBKIT_FOUND)
                set(VALLEY_WEBVIEW TRUE)
            endif()
        endif()
    endif()
endif()

message(STATUS "Kickopotamus: ventana de Bombo ${VALLEY_WEBVIEW}")

juce_add_gui_app(ValleyS
    PRODUCT_NAME "Valley S"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Resources/Icon/ValleyHorizon.png"
    COMPANY_NAME "Halsbert"
    BUNDLE_ID "com.halsbert.valleys"
    VERSION ${PROJECT_VERSION}
    MICROPHONE_PERMISSION_ENABLED TRUE
    NEEDS_CURL FALSE
    NEEDS_WEB_BROWSER ${VALLEY_WEBVIEW}
    NEEDS_WEBVIEW2 ${VALLEY_WEBVIEW})

juce_generate_juce_header(ValleyS)

target_sources(ValleyS PRIVATE
    Source/Main.cpp
    Source/UI/StartupLight.cpp
    Source/Engine/AudioEngine.cpp
    Source/Engine/AudioDeviceHelper.cpp
    Source/Engine/MidiFunctions.cpp
    Source/Engine/Exporter.cpp
    Source/Engine/SelfTest.cpp
    Source/Engine/SelfTestArrange.cpp
    Source/Engine/SelfTestWarp.cpp
    Source/Engine/SelfTestGrillo.cpp
    Source/Engine/SelfTestCaja.cpp
    Source/Engine/SelfTestPercu.cpp
    Source/Engine/SelfTestGranite.cpp
    Source/Engine/SelfTestOrigin2.cpp Source/Engine/SelfTestInserts.cpp
    Source/Engine/SelfTestChameleon.cpp
    Source/Engine/SelfTestSamples.cpp
    Source/Engine/SelfTestTopobajo.cpp
    Source/Engine/SelfTestUse.cpp
    Source/Engine/SelfTestFaces.cpp
    Source/Engine/Fades.cpp
    Source/Engine/ClipAudio.cpp
    Source/Engine/Stretch/StretchCommon.cpp
    Source/Engine/Stretch/ComplexPro.cpp
    Source/Engine/Stretch/Beats.cpp
    Source/Engine/Stretch/Texture.cpp
    Source/Engine/Stretch/Tones.cpp
    Source/Engine/Effects/Effects.cpp
    Source/Engine/Comping.cpp
    Source/Engine/Routing.cpp
    Source/Engine/Benchmark.cpp
    Source/Engine/VirtualDevice.cpp
    Source/Engine/StressTest.cpp
    Source/Engine/Loudness.cpp
    Source/Engine/Kick/KickCore.cpp
    Source/Engine/Kick/KickEngines.cpp
    Source/Engine/Kick/KickFx.cpp
    Source/Engine/Kick/KickRender.cpp
    Source/Engine/Caja/CajaEngines.cpp
    Source/Engine/Percu/PercuEngines.cpp
    Source/Engine/Kick/KickSamples.cpp
    Source/Engine/Kick/Kickopotamus.cpp
    Source/Engine/Percu/PercuKit.cpp
    Source/Engine/Percu/Percuspin.cpp
    Source/Engine/Granite/Granite.cpp
    Source/Engine/Granite/GraniteEngine.cpp
    Source/Engine/Origin2/OriginParams.cpp
    Source/Engine/Origin2/OriginTables.cpp
    Source/Engine/Origin2/OriginTextures.cpp
    Source/Engine/Origin2/OriginOscillator.cpp
    Source/Engine/Origin2/OriginFilter.cpp Source/Engine/Origin2/OriginModels.cpp Source/Engine/Origin2/OriginKernels.cpp Source/Engine/Origin2/OriginFx.cpp
    Source/Engine/Origin2/OriginEngine.cpp Source/Engine/Origin2/OriginVariation.cpp
    Source/Engine/Origin2/Origin2.cpp Source/Engine/Origin2/OriginInserts.cpp
    Source/Engine/Chameleon/ChameleonMap.cpp
    Source/Engine/Chameleon/ChameleonEngine.cpp
    Source/Engine/Chameleon/ChameleonImport.cpp
    Source/Engine/Chameleon/ChameleonSfz.cpp
    Source/Engine/Chameleon/ChameleonSf2.cpp
    Source/Engine/Chameleon/Chameleon.cpp
    Source/Engine/Chameleon/ChameleonLibrary.cpp
    Source/Engine/Grillo/Grillo.cpp
    Source/Engine/Grillo/GrilloCore.cpp
    Source/Engine/Grillo/GrilloEngine.cpp
    Source/Engine/Grillo/GrilloFilters.cpp
    Source/Engine/Grillo/GrilloFx.cpp
    Source/Engine/Grillo/GrilloLibrary.cpp
    Source/Engine/Grillo/GrilloProject.cpp
    Source/Engine/Grillo/GrilloPunch.cpp
    Source/Engine/Grillo/GrilloSamples.cpp
    Source/Engine/Grillo/GrilloAnalysis.cpp
    Source/Engine/Grillo/GrilloScript.cpp
    Source/Engine/Grillo/GrilloTables.cpp
    Source/Engine/Grillo/GrilloVoice.cpp
    Source/Engine/Stretch/Transients.cpp
    Source/Engine/Stretch/Bench.cpp
    Source/UI/MainComponent.cpp
    Source/UI/TransportBar.cpp
    Source/UI/ParameterBox.cpp
    Source/UI/TrackArea.cpp
    Source/UI/TrackAreaDrop.cpp
    Source/UI/AudioDrop.cpp
    Source/UI/DevicePanel.cpp
    Source/UI/PianoRoll.cpp
    Source/UI/ExportWindow.cpp
    Source/UI/CpuMonitor.cpp
    Source/UI/AudioClipEditor.cpp
    Source/UI/AudioSettingsWindow.cpp
    Source/UI/DeviceRack.cpp
    Source/UI/Faces/Face.cpp
    Source/UI/Faces/Pixels.cpp
    Source/UI/Faces/Panel.cpp
    Source/UI/Faces/ModulationFaces.cpp
    Source/UI/Faces/DriveFaces.cpp
    Source/UI/Faces/SpaceFaces.cpp
    Source/UI/Faces/ToolFaces.cpp
    Source/UI/Faces/GraniteFace.cpp
    Source/UI/Origin2/OriginStyle.cpp
    Source/UI/Origin2/OriginControls.cpp
    Source/UI/Origin2/OriginScreens.cpp
    Source/UI/Origin2/OriginSources.cpp
    Source/UI/Origin2/OriginInsertPanel.cpp Source/UI/Origin2/OriginEffects.cpp
    Source/UI/Origin2/OriginLfoEditor.cpp
    Source/UI/Origin2/OriginFilters.cpp
    Source/UI/Origin2/OriginBrowser.cpp Source/UI/Origin2/OriginEditor.cpp
    Source/UI/Origin2/OriginInsertTest.cpp Source/UI/Origin2/OriginWindowTest.cpp Source/UI/Origin2/OriginProbe.cpp
    Source/UI/Chameleon/ChameleonControls.cpp
    Source/UI/Chameleon/ChameleonEditor.cpp
    Source/UI/Faces/CompressorFace.cpp
    Source/UI/Faces/GlueFace.cpp
    Source/UI/Faces/GateFace.cpp
    Source/UI/Faces/LimiterFace.cpp
    Source/UI/Faces/TransientFace.cpp
    Source/UI/Faces/TopobajoFace.cpp
    Source/UI/Faces/SaturatorFace.cpp
    Source/UI/Faces/HorizonFace.cpp
    Source/UI/MixerView.cpp
    Source/UI/PluginWindow.cpp
    Source/UI/NativeWindows.cpp
    Source/UI/TrackAreaComp.cpp
    Source/UI/TrackAreaDrag.cpp
    Source/UI/TrackAreaFades.cpp
    Source/UI/TrackAreaEdit.cpp
    Source/UI/TrackAreaRouting.cpp
    Source/UI/TrackAreaMaster.cpp
    Source/UI/Panels.cpp
    Source/UI/KickView.cpp
    Source/UI/KickEditor.cpp
    Source/UI/PercuView.cpp
    Source/UI/PercuEditor.cpp
    Source/UI/GrilloEditor.cpp
    Source/UI/GrilloView.cpp)

target_include_directories(ValleyS PRIVATE Source)

target_compile_definitions(ValleyS PRIVATE
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:ValleyS,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:ValleyS,JUCE_VERSION>"
    JUCE_USE_CURL=0
    JUCE_MODAL_LOOPS_PERMITTED=1
    JUCE_STRICT_REFCOUNTEDPOINTER=1
    JUCE_PLUGINHOST_VST3=1
    JUCE_PLUGINHOST_AU=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    TRACKTION_ENABLE_TIMESTRETCH_SOUNDTOUCH=1
    TRACKTION_ENABLE_TIMESTRETCH_SIGNALSMITH=1
    $<$<PLATFORM_ID:Linux>:JUCE_JACK=1>)

# En Linux, JUCE pone JUCE_WEB_BROWSER según NEEDS_WEB_BROWSER; en Windows y Mac, aquí
if (WIN32)
    target_compile_definitions(ValleyS PRIVATE
        JUCE_WEB_BROWSER=$<BOOL:${VALLEY_WEBVIEW}>
        $<$<BOOL:${VALLEY_WEBVIEW}>:JUCE_USE_WIN_WEBVIEW2_WITH_STATIC_LINKING=1>)
elseif (APPLE)
    target_compile_definitions(ValleyS PRIVATE JUCE_WEB_BROWSER=0)
endif()

# Fuentes de la interfaz (Inter y JetBrains Mono, licencia OFL), logo, Kickopotamus
# (la página de Bombo, el puente con Valley y los presets ya desempaquetados: Tests/Kick/make_presets.js), Suricaja
# (lo mismo con su página: también Tests/Kick/make_presets.js), Percuspín (igual, con sus kits) y Grillo
# (la página del original, el puente con Valley y su proyecto de demostración: Tests/Grillo/make_demo.js)
juce_add_binary_data(ValleySData SOURCES
    Resources/Icon/Pulso.svg
    Resources/Brand/Graphite.png
    Resources/Brand/Horizon.png
    Resources/Brand/OriginGraphite.png
    Resources/Brand/Dawn.png
    Resources/Fonts/Inter-Regular.ttf
    Resources/Fonts/Inter-SemiBold.ttf
    Resources/Fonts/JetBrainsMono-Regular.ttf
    Resources/Faces/tierra.png
    Resources/Faces/topo1.png
    Resources/Faces/topo2.png
    Resources/Faces/topo3.png
    Resources/Faces/topo4.png
    Resources/Faces/topo5.png
    Resources/Faces/mando_piedra.png
    Resources/Faces/mando_baquelita.png
    Resources/Faces/mando_acero.png
    Resources/Faces/mando_marfil.png
    Resources/Faces/mando_negro.png
    Resources/Faces/mando_mate.png
    Resources/Faces/mando_grafito.png
    Resources/Faces/mando_blanco.png
    Resources/Faces/mando_azul.png
    Resources/Faces/mando_bronce.png
    Resources/Kick/Bombo.html
    Resources/Kick/KickBridge.js
    Resources/Kick/SampleBridge.js
    Resources/Kick/KickPresets.json.gz
    Resources/Caja/Suricaja.html
    Resources/Caja/CajaBridge.js
    Resources/Caja/CajaPresets.json.gz
    Resources/Percu/Percuspin.html
    Resources/Percu/PercuBridge.js
    Resources/Percu/PercuPresets.json.gz
    Resources/Grillo/Grillo.html
    Resources/Grillo/GrilloBridge.js
    Resources/Grillo/GrilloDemo.json
    Resources/Origin/Origin2Presets.json
    Resources/Chameleon/Library.json
    Resources/Origin/Samples/glasses.flac
    Resources/Origin/Samples/piano.flac)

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

# Comparador del motor de Kickopotamus y Suricaja con los originales de Bombo y Suricaja (Tests/Kick/README.md y Tests/Caja/README.md)
option(VALLEY_BUILD_KICK_COMPARE "Compilar el comparador del motor de Kickopotamus" ON)

if (VALLEY_BUILD_KICK_COMPARE)
    add_executable(KickCompare
        Tests/Kick/kick_compare.cpp
        Source/Engine/Kick/KickCore.cpp
        Source/Engine/Kick/KickEngines.cpp
        Source/Engine/Kick/KickFx.cpp
        Source/Engine/Kick/KickRender.cpp
        Source/Engine/Caja/CajaEngines.cpp
        Source/Engine/Percu/PercuEngines.cpp)

    if (MSVC)
        target_compile_options(KickCompare PRIVATE /utf-8)
    endif()
endif()

# Comparador del motor de Grillo con el original (Tests/Grillo/README.md)
option(VALLEY_BUILD_GRILLO_COMPARE "Compilar el comparador del motor de Grillo" ON)

if (VALLEY_BUILD_GRILLO_COMPARE)
    add_executable(GrilloCompare
        Tests/Grillo/grillo_compare.cpp
        Source/Engine/Grillo/GrilloCore.cpp
        Source/Engine/Grillo/GrilloEngine.cpp
        Source/Engine/Grillo/GrilloFilters.cpp
        Source/Engine/Grillo/GrilloFx.cpp
        Source/Engine/Grillo/GrilloProject.cpp
        Source/Engine/Grillo/GrilloPunch.cpp
        Source/Engine/Grillo/GrilloSamples.cpp
        Source/Engine/Grillo/GrilloAnalysis.cpp
        Source/Engine/Grillo/GrilloScript.cpp
        Source/Engine/Grillo/GrilloTables.cpp
        Source/Engine/Grillo/GrilloVoice.cpp)

    if (MSVC)
        target_compile_options(GrilloCompare PRIVATE /utf-8)
    endif()
endif()

# Piezas de ORIGIN que se prueban sueltas, sin abrir el programa (Tests/Origin/README.md)
option(VALLEY_BUILD_ORIGIN_TESTS "Compilar las pruebas sueltas de ORIGIN" ON)

if (VALLEY_BUILD_ORIGIN_TESTS)
    foreach (test motor)
        add_executable(Origin_${test}_test Tests/Origin/${test}_test.cpp)

        if (MSVC)
            target_compile_options(Origin_${test}_test PRIVATE /utf-8)
        endif()
    endforeach()

    # El motor de ORIGIN, sin JUCE ni Tracktion
    target_sources(Origin_motor_test PRIVATE Source/Engine/Origin2/OriginEngine.cpp Source/Engine/Origin2/OriginVariation.cpp Source/Engine/Origin2/OriginFilter.cpp Source/Engine/Origin2/OriginModels.cpp Source/Engine/Origin2/OriginKernels.cpp Source/Engine/Origin2/OriginFx.cpp Source/Engine/Origin2/OriginOscillator.cpp Source/Engine/Origin2/OriginParams.cpp
        Source/Engine/Origin2/OriginTables.cpp Source/Engine/Origin2/OriginTextures.cpp Source/Engine/Granite/GraniteEngine.cpp)
    target_include_directories(Origin_motor_test PRIVATE libs/tracktion_engine/modules/3rd_party/choc)

    # El motor de Chameleon, igual (Tests/Chameleon/README.md)
    add_executable(Chameleon_motor_test Tests/Chameleon/motor_test.cpp Source/Engine/Chameleon/ChameleonEngine.cpp Source/Engine/Chameleon/ChameleonMap.cpp Source/Engine/Chameleon/ChameleonImport.cpp Source/Engine/Chameleon/ChameleonSfz.cpp Source/Engine/Chameleon/ChameleonSf2.cpp)
    target_include_directories(Chameleon_motor_test PRIVATE Source)

    if (MSVC)
        target_compile_options(Chameleon_motor_test PRIVATE /utf-8)
    endif()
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
