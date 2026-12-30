# Valley S. · pequeños cambios sobre Tracktion Engine para los modos de warp propios
# (Beats, Texture y Complex Pro). Se aplican al configurar; si ya están, no hace nada.
#
# - tracktion_WaveNode.cpp: cuando el clip usa un modo propio, el audio pasa por un
#   lector de Valley S. (Source/Engine/Stretch/TracktionStretchHook.h) que hace en un
#   solo paso el warp, el tempo y el tono.
# - tracktion_TimeStretch.h/.cpp: las opciones de estiramiento del clip llevan un texto
#   más con los ajustes del modo (Preservar, Grano, Formantes…).
# - tracktion_ExternalPlugin.h/.cpp (VALLEY_PLUGIN_GUARD): si un plugin externo falla al
#   procesar o al prepararse (acceso inválido…), Valley S. lo desactiva y sigue sonando.
#   La llamada al plugin pasa por una guardia (Source/UI/NativeWindows.cpp, SEH de Windows);
#   el plugin que ha fallado no se vuelve a llamar ni se destruye (su código podría volver a fallar).
# - tracktion_ExternalPlugin.h/.cpp y tracktion_ExternalAutomatableParameter.h (VALLEY_MOVED): ORIGIN lleva
#   plugins dentro y su matriz les mueve los mandos desde el hilo de audio. Lo que suma la matriz se oye, pero
#   no cambia el valor del usuario: sin esto, al leerlo de vuelta del plugin, se quedaba con lo movido.
# - tracktion_EditUtilities.cpp (VALLEY_GUEST): un plugin que va dentro de otro (los de la cadena de ORIGIN) es de
#   la pista de ese: su automatización se graba, y su nombre dice dónde está.
# - tracktion_FourOscPlugin.h/.cpp y tracktion_Oscillators.cpp (VALLEY_4OSC): el sinte 4OSC gasta mucho
#   menos sin cambiar su sonido: los parámetros que no se están moviendo no se recalculan (un pow menos
#   por parámetro, voz y bloque de 32 muestras), el filtro solo recalcula sus coeficientes cuando cambian
#   y las tablas de ondas se crean una vez por frecuencia de muestreo (antes, cada vez que se preparaba
#   la reproducción: exportar, rebotar, añadir pistas…).
# - tracktion_CrashTracer.h (VALLEY_NO_CRASH_TRACER): las marcas CRASH_TRACER de Tracktion apuntaban cada
#   llamada en una lista global protegida por un único cerrojo de espera activa, también en los hilos de
#   audio: con muchas pistas se pisaban entre ellos (bloques de hasta 1 s en la prueba de estrés). Valley S.
#   tiene su propio informe de fallos (pila con nombres de funciones), así que se desactivan.
# - tracktion_EditNodeBuilder.cpp (VALLEY_SRC): al exportar, los audios con otra frecuencia de muestreo
#   (p. ej. 44,1 kHz en un proyecto a 48 kHz) se convierten con la mejor calidad (sinc de libsamplerate),
#   aunque al reproducir se use una más ligera. Y un clip con un modo de warp propio pero sin warp ni
#   cambio de tono se lee directo, sin pasar por el motor de estirado (más ligero y más limpio).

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

# Si el archivo tiene una versión anterior del parche (marca sin la versión actual), se recupera el original
function(valley_restore_if_outdated te_dir rel_path marker version)
    set(f "${te_dir}/modules/tracktion_engine/${rel_path}")
    file(READ "${f}" c)

    if (c MATCHES "${marker}" AND NOT c MATCHES "${marker} ${version}")
        execute_process(COMMAND git checkout -- "${rel_path}"
                        WORKING_DIRECTORY "${te_dir}/modules/tracktion_engine"
                        RESULT_VARIABLE restored)

        if (NOT restored EQUAL 0)
            message(FATAL_ERROR "Valley S.: no puedo restaurar ${rel_path} para actualizar el parche (git checkout en libs/tracktion_engine).")
        endif()
    endif()
endfunction()

function(valley_patch_plugin_guard te_dir)
    valley_restore_if_outdated("${te_dir}" "plugins/external/tracktion_ExternalPlugin.h" "VALLEY_PLUGIN_GUARD" "2")
    valley_restore_if_outdated("${te_dir}" "plugins/external/tracktion_ExternalPlugin.cpp" "VALLEY_PLUGIN_GUARD" "2")

    #--------------------------------------------------------------------------
    set(f "${te_dir}/modules/tracktion_engine/plugins/external/tracktion_ExternalPlugin.h")
    file(READ "${f}" c)

    if (NOT c MATCHES "VALLEY_PLUGIN_GUARD")
        string(REPLACE "\r\n" "\n" c "${c}")
        valley_replace(c [=[    /** Returns the underlying juce::AudioPluginInstance, or nullptr if not yet loaded. */
    juce::AudioPluginInstance* getAudioPluginInstance() const;]=] [=[    /** Returns the underlying juce::AudioPluginInstance, or nullptr if not yet loaded. */
    juce::AudioPluginInstance* getAudioPluginInstance() const;

    // VALLEY_PLUGIN_GUARD 2 · Valley S.: si el plugin falla al procesar, queda desactivado y no se le vuelve a llamar
    bool hasCrashed() const noexcept                { return valleyCrashed.load (std::memory_order_acquire); }
    juce::uint32 getCrashCode() const noexcept      { return valleyCrashCode.load (std::memory_order_acquire); }
    using GuardedCall = unsigned int (*) (void (*) (void*), void*);
    static inline GuardedCall valleyGuard = nullptr;            // lo pone Valley S. (Windows: SEH)
    static inline std::atomic<int> valleyCrashCount { 0 };     // sube con cada fallo (para avisar)
    void valleyMarkCrashed (juce::uint32 code) noexcept;
    std::atomic<bool> valleyCrashed { false };
    std::atomic<juce::uint32> valleyCrashCode { 0 };]=] "guardia de plugins (cabecera)")
        file(WRITE "${f}" "${c}")
        message(STATUS "Valley S.: parche aplicado a tracktion_ExternalPlugin.h")
    endif()

    #--------------------------------------------------------------------------
    set(f "${te_dir}/modules/tracktion_engine/plugins/external/tracktion_ExternalPlugin.cpp")
    file(READ "${f}" c)

    if (NOT c MATCHES "VALLEY_PLUGIN_GUARD")
        string(REPLACE "\r\n" "\n" c "${c}")

        # Llamadas al plugin a través de la guardia
        valley_replace(c [=[void ExternalPlugin::initialise (const PluginInitialisationInfo& info)
{]=] [=[//==============================================================================
// VALLEY_PLUGIN_GUARD 2 · Valley S.: las llamadas que hacen sonar o preparan el plugin pasan por una guardia
namespace
{
    struct ValleyPluginCall
    {
        juce::AudioPluginInstance* instance;
        juce::AudioBuffer<float>* buffer;
        juce::MidiBuffer* midi;
        bool bypassed;
    };

    void valleyRunPluginBlock (void* context)
    {
        auto& c = *static_cast<ValleyPluginCall*> (context);

        if (c.bypassed)
            c.instance->processBlockBypassed (*c.buffer, *c.midi);
        else
            c.instance->processBlock (*c.buffer, *c.midi);
    }

    juce::uint32 valleyProcessGuarded (juce::AudioPluginInstance& pi, juce::AudioBuffer<float>& buffer,
                                       juce::MidiBuffer& midi, bool bypassed)
    {
        ValleyPluginCall c { &pi, &buffer, &midi, bypassed };

        if (ExternalPlugin::valleyGuard != nullptr)
            return ExternalPlugin::valleyGuard (valleyRunPluginBlock, &c);

        valleyRunPluginBlock (&c);
        return 0;
    }

    struct ValleyPrepareCall
    {
        juce::AudioPluginInstance* instance;
        double sampleRate;
        int blockSize;
    };

    void valleyRunPrepare (void* context)
    {
        auto& c = *static_cast<ValleyPrepareCall*> (context);
        c.instance->prepareToPlay (c.sampleRate, c.blockSize);
    }
}

void ExternalPlugin::valleyMarkCrashed (juce::uint32 code) noexcept
{
    valleyCrashCode = code;
    isInstancePrepared = false;
    hasLoadedInstance = false;   // desde ahora getAudioPluginInstance() da null: nadie más le llama
    valleyCrashed = true;
    ++valleyCrashCount;
}

void ExternalPlugin::initialise (const PluginInitialisationInfo& info)
{]=] "guardia de plugins (funciones)")

        valley_replace(c [=[        if (processedBypass)
            pluginInstance.processBlockBypassed (asb, midiBuffer);
        else
            pluginInstance.processBlock (asb, midiBuffer);]=] [=[        if (auto crashCode = valleyProcessGuarded (pluginInstance, asb, midiBuffer, processedBypass))
        {
            valleyMarkCrashed (crashCode);
            asb.clear();
            return;
        }]=] "guardia de plugins (procesar)")

        valley_replace(c [=[        if (processedBypass)
            pi->processBlockBypassed (asb.buffer, midiBuffer);
        else
            pi->processBlock (asb.buffer, midiBuffer);]=] [=[        if (auto crashCode = valleyProcessGuarded (*pi, asb.buffer, midiBuffer, processedBypass))
            valleyMarkCrashed (crashCode);]=] "guardia de plugins (procesar sin audio)")

        valley_replace(c [=[        if (! isInstancePrepared)
        {
            pi->prepareToPlay (info.sampleRate, info.blockSizeSamples);
            isInstancePrepared = true;
        }
        else if (info.sampleRate != lastSampleRate || info.blockSizeSamples != lastBlockSizeSamples)
        {
            pi->prepareToPlay (info.sampleRate, info.blockSizeSamples);
        }]=] [=[        if (! isInstancePrepared || info.sampleRate != lastSampleRate || info.blockSizeSamples != lastBlockSizeSamples)
        {
            ValleyPrepareCall call { pi, info.sampleRate, info.blockSizeSamples };
            juce::uint32 crashCode = 0;

            if (valleyGuard != nullptr)
                crashCode = valleyGuard (valleyRunPrepare, &call);
            else
                valleyRunPrepare (&call);

            if (crashCode != 0)
            {
                valleyMarkCrashed (crashCode);
                playhead.reset();
                latencySamples = 0;
                latencySeconds = 0.0;
                return;
            }

            isInstancePrepared = true;
        }]=] "guardia de plugins (preparar)")

        # Un plugin que ha fallado no se destruye
        valley_replace(c [=[        if (auto pi = loadedInstance->releaseInstance())
        {]=] [=[        if (auto pi = loadedInstance->releaseInstance())
        {
            // VALLEY_PLUGIN_GUARD: un plugin que ha fallado no se destruye (su código podría volver a fallar)
            if (valleyCrashed)
            {
                (void) pi.release();
                return;
            }
]=] "guardia de plugins (no destruir)")

        file(WRITE "${f}" "${c}")
        message(STATUS "Valley S.: parche aplicado a tracktion_ExternalPlugin.cpp")
    endif()
endfunction()

# Los mandos de un plugin externo, movidos por quien lo lleva dentro (Source/Engine/Origin2/OriginInserts.cpp)
function(valley_patch_moved_parameters te_dir)
    set(f "${te_dir}/modules/tracktion_engine/plugins/external/tracktion_ExternalPlugin.h")
    file(READ "${f}" c)

    if (NOT c MATCHES "VALLEY_MOVED")
        string(REPLACE "\r\n" "\n" c "${c}")
        valley_replace(c [=[    /** Returns the underlying juce::AudioPluginInstance, or nullptr if not yet loaded. */]=] [=[    // VALLEY_MOVED 1 · Valley S.: quien lleva el plugin dentro le mueve un mando desde el hilo de audio. El valor del usuario no cambia
    static bool valleyCanMove (AutomatableParameter&);                          // si es un mando de un plugin externo (hilo de mensajes)
    static void valleyMove (AutomatableParameter&, float offset) noexcept;      // solo los que se puede; 0 lo suelta

    /** Returns the underlying juce::AudioPluginInstance, or nullptr if not yet loaded. */]=] "mandos movidos (cabecera)")
        file(WRITE "${f}" "${c}")
        message(STATUS "Valley S.: parche aplicado a tracktion_ExternalPlugin.h (mandos movidos)")
    endif()

    set(f "${te_dir}/modules/tracktion_engine/plugins/external/tracktion_ExternalPlugin.cpp")
    file(READ "${f}" c)

    if (NOT c MATCHES "VALLEY_MOVED")
        string(REPLACE "\r\n" "\n" c "${c}")
        valley_replace(c [=[void ExternalPlugin::deleteFromParent()
{]=] [=[// VALLEY_MOVED 1 · Valley S.
bool ExternalPlugin::valleyCanMove (AutomatableParameter& p)                            { return dynamic_cast<ExternalAutomatableParameter*> (&p) != nullptr; }
void ExternalPlugin::valleyMove (AutomatableParameter& p, float offset) noexcept        { static_cast<ExternalAutomatableParameter&> (p).valleyMove (offset); }

void ExternalPlugin::deleteFromParent()
{]=] "mandos movidos")
        file(WRITE "${f}" "${c}")
        message(STATUS "Valley S.: parche aplicado a tracktion_ExternalPlugin.cpp (mandos movidos)")
    endif()

    set(f "${te_dir}/modules/tracktion_engine/plugins/external/tracktion_ExternalAutomatableParameter.h")
    file(READ "${f}" c)

    if (NOT c MATCHES "VALLEY_MOVED")
        string(REPLACE "\r\n" "\n" c "${c}")
        valley_replace(c [=[    void valueChangedByPlugin()
    {
        if (auto p = getParam())]=] [=[    // VALLEY_MOVED 1 · Valley S.: lo que suena es el valor del usuario más lo que suma quien lleva el plugin dentro. Hilo de audio
    void valleyMove (float offset) noexcept
    {
        valleyMoved.store (offset != 0.0f, std::memory_order_relaxed);

        if (auto p = getParam())
            if (const float v = juce::jlimit (0.0f, 1.0f, getCurrentValue() + offset); v != p->getValue())
                p->setValue (v);
    }

    void valueChangedByPlugin()
    {
        if (valleyMoved.load (std::memory_order_relaxed))
            return;     // el plugin tiene lo movido, no lo del usuario

        if (auto p = getParam())]=] "mandos movidos (valor)")
        valley_replace(c [=[    void parameterValueChanged (int index, float /*newValue*/) override
    {
        if (parameterIndex == index)
            triggerAsyncUpdate();
        else
            jassertfalse;
    }]=] [=[    // VALLEY_MOVED: mientras se mueve, del usuario solo es lo que hace con el ratón en la ventana del plugin
    std::atomic<bool> valleyMoved { false }, valleyTouched { false }, valleyTold { false };
    std::atomic<float> valleyValue { 0.0f };

    void parameterValueChanged (int index, float newValue) override
    {
        if (valleyTouched)
        {
            valleyValue = newValue;
            valleyTold = true;
        }

        if (parameterIndex == index)
            triggerAsyncUpdate();
        else
            jassertfalse;
    }]=] "mandos movidos (aviso)")
        valley_replace(c [=[        if (parameterIndex == index)
        {
            if (gestureIsStarting)
            {]=] [=[        if (parameterIndex == index)
        {
            valleyTouched = gestureIsStarting;

            if (gestureIsStarting)
            {]=] "mandos movidos (gesto)")
        valley_replace(c [=[        if (automatableEditElement.edit.isLoading() || hasActiveModifierAssignments())
            return;
]=] [=[        if (automatableEditElement.edit.isLoading() || hasActiveModifierAssignments())
            return;

        if (valleyMoved.load (std::memory_order_relaxed))
        {
            if (valleyTold.exchange (false))
                setParameter (valleyValue, juce::sendNotification);

            return;
        }

        valleyTold = false;
]=] "mandos movidos (valor del usuario)")
        file(WRITE "${f}" "${c}")
        message(STATUS "Valley S.: parche aplicado a tracktion_ExternalAutomatableParameter.h")
    endif()
endfunction()

# La pista de un plugin que va dentro de otro
function(valley_patch_guest_track te_dir)
    set(f "${te_dir}/modules/tracktion_engine/model/edit/tracktion_EditUtilities.cpp")
    file(READ "${f}" c)

    if (NOT c MATCHES "VALLEY_GUEST")
        string(REPLACE "\r\n" "\n" c "${c}")
        valley_replace(c [=[Track* getTrackContainingPlugin (const Edit& edit, const Plugin* p)
{]=] [=[Track* getTrackContainingPlugin (const Edit& edit, const Plugin* p)
{
    // VALLEY_GUEST 1 · Valley S.: un plugin que va dentro de otro (ORIGIN) es de la pista de ese
    if (p != nullptr)
        for (auto v = p->state.getParent(); v.isValid(); v = v.getParent())
            if (v.hasType (IDs::PLUGIN))
                if (auto host = p->edit.getPluginCache().getPluginFor (v))
                    return getTrackContainingPlugin (edit, host.get());
]=] "pista de un plugin de dentro")
        file(WRITE "${f}" "${c}")
        message(STATUS "Valley S.: parche aplicado a tracktion_EditUtilities.cpp")
    endif()
endfunction()

function(valley_patch_fourosc te_dir)
    valley_restore_if_outdated("${te_dir}" "plugins/effects/tracktion_FourOscPlugin.h" "VALLEY_4OSC" "1")
    valley_restore_if_outdated("${te_dir}" "plugins/effects/tracktion_FourOscPlugin.cpp" "VALLEY_4OSC" "1")
    valley_restore_if_outdated("${te_dir}" "utilities/tracktion_Oscillators.cpp" "VALLEY_4OSC" "1")

    #--------------------------------------------------------------------------
    set(f "${te_dir}/modules/tracktion_engine/plugins/effects/tracktion_FourOscPlugin.h")
    file(READ "${f}" c)

    if (NOT c MATCHES "VALLEY_4OSC")
        string(REPLACE "\r\n" "\n" c "${c}")
        valley_replace(c [=[    T getCurrentValue()                     { return currentValue; }]=] [=[    T getCurrentValue()                     { return currentValue; }
    bool isSmoothing() const                { return currentValue != targetValue; }   // VALLEY_4OSC 1]=] "4OSC (suavizado)")
        valley_replace(c [=[    float paramValue (AutomatableParameter::Ptr param);]=] [=[    float paramValue (const AutomatableParameter::Ptr& param);]=] "4OSC (parámetros del plugin)")
        file(WRITE "${f}" "${c}")
        message(STATUS "Valley S.: parche aplicado a tracktion_FourOscPlugin.h")
    endif()

    #--------------------------------------------------------------------------
    set(f "${te_dir}/modules/tracktion_engine/plugins/effects/tracktion_FourOscPlugin.cpp")
    file(READ "${f}" c)

    if (NOT c MATCHES "VALLEY_4OSC")
        string(REPLACE "\r\n" "\n" c "${c}")

        # Parámetros de cada voz: sin copiar el puntero (sin contador atómico) y, si no se está moviendo,
        # su valor directo (sin convertir desde 0..1, que cuesta un pow en los rangos con curva)
        valley_replace(c [=[    float paramValue (AutomatableParameter::Ptr param)
    {
        jassert (param != nullptr);
        if (param == nullptr)
            return 0.0f;

        auto smoothItr = smoothers.find (param.get());
        if (smoothItr == smoothers.end())
            return param->getCurrentValue();

        auto modItr = synth.modMatrix.find (param.get());
        if (modItr == synth.modMatrix.end() || ! modItr->second.isModulated())
        {
            smoothItr->second.setValue (param->getCurrentNormalisedValue());

            if (snapAllValues)
                smoothItr->second.snapToValue();

            return param->valueRange.convertFrom0to1 (smoothItr->second.getCurrentValue());
        }]=] [=[    float paramValue (const AutomatableParameter::Ptr& param)   // VALLEY_4OSC 1
    {
        jassert (param != nullptr);
        if (param == nullptr)
            return 0.0f;

        auto smoothItr = smoothers.find (param.get());
        if (smoothItr == smoothers.end())
            return param->getCurrentValue();

        auto modItr = synth.modMatrix.find (param.get());
        if (modItr == synth.modMatrix.end() || ! modItr->second.isModulated())
        {
            smoothItr->second.setValue (param->getCurrentNormalisedValue());

            if (snapAllValues)
                smoothItr->second.snapToValue();

            // Valley S.: quieto, su valor es el del parámetro (el mismo número, sin el pow de la conversión)
            if (! smoothItr->second.isSmoothing())
                return param->getCurrentValue();

            return param->valueRange.convertFrom0to1 (smoothItr->second.getCurrentValue());
        }]=] "4OSC (parámetros de la voz)")

        # Coeficientes del filtro: solo cuando cambian el tipo, la frecuencia o la resonancia
        valley_replace(c [=[        if (type != 0)
        {
            juce::IIRCoefficients coefs1, coefs2;]=] [=[        if (type != 0 && (type != valleyCoefType || lastFilterFreq != valleyCoefFreq || q != valleyCoefQ
                           || currentSampleRate != valleyCoefRate))
        {
            valleyCoefType = type;
            valleyCoefFreq = lastFilterFreq;
            valleyCoefQ = q;
            valleyCoefRate = currentSampleRate;
            juce::IIRCoefficients coefs1, coefs2;]=] "4OSC (coeficientes del filtro)")

        valley_replace(c [=[    ValueSmoother<float> filterFrequencySmoother;

    bool retrigger = false,]=] [=[    ValueSmoother<float> filterFrequencySmoother;
    int valleyCoefType = -1;                                   // VALLEY_4OSC: últimos coeficientes calculados
    float valleyCoefFreq = -1.0f, valleyCoefQ = -1.0f;
    double valleyCoefRate = 0.0;

    bool retrigger = false,]=] "4OSC (memoria del filtro)")

        valley_replace(c [=[float FourOscPlugin::paramValue (AutomatableParameter::Ptr param)]=] [=[float FourOscPlugin::paramValue (const AutomatableParameter::Ptr& param)]=] "4OSC (parámetros del plugin, cpp)")
        file(WRITE "${f}" "${c}")
        message(STATUS "Valley S.: parche aplicado a tracktion_FourOscPlugin.cpp")
    endif()

    #--------------------------------------------------------------------------
    set(f "${te_dir}/modules/tracktion_engine/utilities/tracktion_Oscillators.cpp")
    file(READ "${f}" c)

    if (NOT c MATCHES "VALLEY_4OSC")
        string(REPLACE "\r\n" "\n" c "${c}")
        valley_replace(c [=[BandlimitedWaveLookupTables::Ptr BandlimitedWaveLookupTables::getLookupTables (double sampleRate)
{
    for (auto table : tableCache)
        if (table->sampleRate == sampleRate)
            return table;

    Ptr table = new BandlimitedWaveLookupTables (sampleRate, 1024);
    return table;
}]=] [=[BandlimitedWaveLookupTables::Ptr BandlimitedWaveLookupTables::getLookupTables (double sampleRate)
{
    // VALLEY_4OSC 1 · Valley S.: las tablas se guardan mientras dure el programa (crearlas cuesta mucho
    // y antes se rehacían cada vez que se preparaba la reproducción). Con cerrojo: se pueden pedir desde varios hilos.
    static juce::CriticalSection lock;
    static juce::ReferenceCountedArray<BandlimitedWaveLookupTables> keepAlive;
    const juce::ScopedLock sl (lock);

    for (auto table : tableCache)
        if (table->sampleRate == sampleRate)
            return table;

    Ptr table = new BandlimitedWaveLookupTables (sampleRate, 1024);
    keepAlive.add (table);
    return table;
}]=] "4OSC (tablas de ondas)")
        file(WRITE "${f}" "${c}")
        message(STATUS "Valley S.: parche aplicado a tracktion_Oscillators.cpp")
    endif()
endfunction()

function(valley_patch_crash_tracer te_dir)
    valley_restore_if_outdated("${te_dir}" "utilities/tracktion_CrashTracer.h" "VALLEY_NO_CRASH_TRACER" "1")
    set(f "${te_dir}/modules/tracktion_engine/utilities/tracktion_CrashTracer.h")
    file(READ "${f}" c)

    if (NOT c MATCHES "VALLEY_NO_CRASH_TRACER")
        string(REPLACE "\r\n" "\n" c "${c}")
        valley_replace(c [=[/** This macro adds the current location to a stack which gets logged if a crash happens. */
#define CRASH_TRACER            const CrashStackTracer JUCE_JOIN_MACRO (__crashTrace, __LINE__) (__FILE__, __FUNCTION__, __LINE__, nullptr);

/** This macro adds the current location and the name of a plugin to a stack which gets logged if a crash happens. */
#define CRASH_TRACER_PLUGIN(p)  const CrashStackTracer JUCE_JOIN_MACRO (__crashTrace, __LINE__) (__FILE__, __FUNCTION__, __LINE__, p);]=] [=[// VALLEY_NO_CRASH_TRACER 1 · Valley S.: desactivadas. Cada marca apuntaba la llamada en una lista global con
// un único cerrojo de espera activa (también en los hilos de audio): con muchas pistas los hilos se pisaban.
// Valley S. tiene su propio informe de fallos.
#define CRASH_TRACER
#define CRASH_TRACER_PLUGIN(p)]=] "marcas CRASH_TRACER")
        file(WRITE "${f}" "${c}")
        message(STATUS "Valley S.: parche aplicado a tracktion_CrashTracer.h")
    endif()
endfunction()

function(valley_patch_src te_dir)
    valley_restore_if_outdated("${te_dir}" "playback/graph/tracktion_EditNodeBuilder.cpp" "VALLEY_SRC" "2")
    set(f "${te_dir}/modules/tracktion_engine/playback/graph/tracktion_EditNodeBuilder.cpp")
    file(READ "${f}" c)

    if (NOT c MATCHES "VALLEY_SRC")
        string(REPLACE "\r\n" "\n" c "${c}")
        valley_replace(c [=[clip.getResamplingQuality()]=] [=[(params.forRendering ? ResamplingQuality::sincBest : clip.getResamplingQuality()) /* VALLEY_SRC 2 */]=] "calidad de conversión al exportar")
        # Un clip con modo de warp propio (Beats, Texture, Complex Pro: 100-102) pero sin warp ni cambio de
        # tono no necesita estirarse: se lee directo (más ligero y con la conversión de frecuencia de calidad)
        valley_replace(c [=[        const auto timeStretcherMode = clip.getActualTimeStretchMode();]=] [=[        auto timeStretcherMode = clip.getActualTimeStretchMode();

        // VALLEY_SRC 2 · Valley S.: modo propio sin warp ni tono = lectura directa
        if ((int) timeStretcherMode >= 100 && (int) timeStretcherMode <= 102
             && ! clip.getAutoTempo() && ! clip.getAutoPitch() && clip.getPitchChange() == 0.0f)
            timeStretcherMode = TimeStretcher::disabled;]=] "modo propio sin warp")
        file(WRITE "${f}" "${c}")
        message(STATUS "Valley S.: parche aplicado a tracktion_EditNodeBuilder.cpp")
    endif()
endfunction()

# Tras el parche del warp: el lector de audio sin cambio de frecuencia ni de velocidad copia tal cual
# El primer bloque de un render con efectos con latencia se escribía desde la muestra 0 en vez de saltarse la latencia:
# el principio de cada exportación o pista congelada salía desplazado (y dependía del tamaño de búfer)
function(valley_patch_render_offset te_dir)
    set(f "${te_dir}/modules/tracktion_engine/playback/graph/tracktion_NodeRenderContext.cpp")
    file(READ "${f}" c)

    if (NOT c MATCHES "VALLEY_RENDER_OFFSET")
        string(REPLACE "\r\n" "\n" c "${c}")
        valley_replace(c [=[    juce::AudioBuffer<float> buffer (block.data.channels, numOutputChans, blockSizeSamples);]=] [=[    // VALLEY_RENDER_OFFSET 1: la vista puede empezar más adelante (latencia descartada): respetar su desplazamiento
    float* valleyChannels[64] = {};

    for (int ch = 0; ch < juce::jmin (64, numOutputChans); ++ch)
        valleyChannels[ch] = block.data.channels[ch] + block.data.offset;

    juce::AudioBuffer<float> buffer (valleyChannels, juce::jmin (64, numOutputChans), blockSizeSamples);]=] "desplazamiento del primer bloque")
        file(WRITE "${f}" "${c}")
        message(STATUS "Valley S.: parche aplicado a tracktion_NodeRenderContext.cpp (principio del render)")
    endif()
endfunction()

# La salida de una pista a otra se guardaba como «track 3» (su posición): al reordenar pistas y deshacer podía acabar
# en otra pista. Ahora lleva también el identificador: «track 3 (id 1034)». Los proyectos antiguos se leen igual.
function(valley_patch_track_output te_dir)
    set(f "${te_dir}/modules/tracktion_engine/model/tracks/tracktion_TrackOutput.cpp")
    file(READ "${f}" c)

    if (NOT c MATCHES "VALLEY_TRACK_OUTPUT")
        string(REPLACE "\r\n" "\n" c "${c}")
        valley_replace(c [=[        for (auto at : getAudioTracks (owner.edit))
        {
            if (at->getAudioTrackNumber() == trackNum)]=] [=[        // VALLEY_TRACK_OUTPUT 1 · Valley S.: si lleva el identificador de la pista, manda él (la posición cambia al reordenar)
        const auto valleyID = EditItemID::fromString (outputDevice.get().fromFirstOccurrenceOf ("(id ", false, false)
                                                                        .upToFirstOccurrenceOf (")", false, false));

        if (valleyID.isValid())
        {
            auto valleyDest = findAudioTrackForID (owner.edit, valleyID);

            // Si aún no existe (al deshacer un borrado), se apunta igual: aparecerá después
            if (valleyDest == nullptr || ! valleyDest->getOutput().feedsInto (&owner))
                destTrackID = valleyID;
        }
        else for (auto at : getAudioTracks (owner.edit))
        {
            if (at->getAudioTrackNumber() == trackNum)]=] "salida a una pista por identificador")
        valley_replace(c [=[juce::String ("track") + " " + juce::String (track->getAudioTrackNumber())]=] [=[juce::String ("track") + " " + juce::String (track->getAudioTrackNumber()) + " (id " + track->itemID.toString() + ")"]=] "guardar el identificador de la salida")
        file(WRITE "${f}" "${c}")
        message(STATUS "Valley S.: parche aplicado a tracktion_TrackOutput.cpp")
    endif()
endfunction()

# Curvas de fundido libres (pendiente e inclinación, como en Ableton Live), guardadas en el tipo de fundido
function(valley_patch_fade_curve te_dir)
    set(f "${te_dir}/modules/tracktion_engine/utilities/tracktion_AudioFadeCurve.h")
    file(READ "${f}" c)

    if (NOT c MATCHES "VALLEY_FADE_CURVE")
        string(REPLACE "\r\n" "\n" c "${c}")
        valley_replace(c [=[        sCurve  = 4
    };]=] [=[        sCurve  = 4,

        // VALLEY_FADE_CURVE 1 · Valley S.: de 0x10000 a 0x1ffff, curva libre: 0x10000 | (inclinación << 8) | pendiente,
        // cada una de -1 a 1 guardada como 128 + 100 x valor
        valleyCustomFirst = 0x10000,
        valleyCustomLast  = 0x1ffff
    };

    static bool isValleyCustom (Type t) noexcept        { return (int) t >= (int) valleyCustomFirst && (int) t <= (int) valleyCustomLast; }

    /** Exponentes de una curva libre: g(x) = s^n / (s^n + (1 - s)^n), con s = x^p. */
    struct ValleyShape
    {
        explicit ValleyShape (Type t) noexcept
        {
            const float skew  = (float) ((((int) t >> 8) & 0xff) - 128) / 100.0f;
            const float slope = (float) (((int) t & 0xff) - 128) / 100.0f;
            p = std::pow (3.0f, -skew);
            n = std::pow (slope > 0.0f ? 4.0f : 2.5f, slope);
        }

        float gain (float alpha) const noexcept
        {
            if (alpha <= 0.0f)  return 0.0f;
            if (alpha >= 1.0f)  return 1.0f;

            const float s = std::pow (alpha, p);
            const float a = std::pow (s, n), b = std::pow (std::max (0.0f, 1.0f - s), n);
            return a / (a + b);
        }

        float p = 1.0f, n = 1.0f;
    };]=] "tipos de curva libres")
        valley_replace(c [=[        if (type == convex)    return alphaToGain<Convex>  (alpha);]=] [=[        if (isValleyCustom (type))  return ValleyShape (type).gain (alpha);

        if (type == convex)    return alphaToGain<Convex>  (alpha);]=] "ganancia de la curva libre")
        valley_replace(c [=[        jassert (numSamples > 0);

        switch (type)]=] [=[        jassert (numSamples > 0);

        if (isValleyCustom (type))
        {
            // La curva se calcula cada 16 muestras y en medio va recta (std::pow en cada muestra sería caro)
            const ValleyShape shape (type);
            const float delta = (endAlpha - startAlpha) / (float) numSamples;
            float g = shape.gain (startAlpha);

            for (int done = 0; done < numSamples;)
            {
                const int len = std::min (16, numSamples - done);
                const float next = shape.gain (startAlpha + delta * (float) (done + len));
                const float step = (next - g) / (float) len;

                for (int i = 0; i < len; ++i)
                    dest.apply (g + step * (float) i);

                g = next;
                done += len;
            }

            return;
        }

        switch (type)]=] "aplicar la curva libre")
        file(WRITE "${f}" "${c}")
        message(STATUS "Valley S.: parche aplicado a tracktion_AudioFadeCurve.h")
    endif()
endfunction()

function(valley_patch_src_passthrough te_dir)
    set(f "${te_dir}/modules/tracktion_engine/playback/graph/tracktion_WaveNode.cpp")
    file(READ "${f}" c)

    if (NOT c MATCHES "VALLEY_SRC_PASS")
        string(REPLACE "\r\n" "\n" c "${c}")
        valley_replace(c [=[    else if (resamplingQuality == ResamplingQuality::lagrange)
        resamplerAudioReader    = std::make_unique<LagrangeResamplerReader> (std::move (loopReader), outputSampleRate);]=] [=[    else if (resamplingQuality == ResamplingQuality::lagrange
             || (timestretchDisabled && syncTempo == SyncTempo::no && speedRatio == 1.0
                 && loopReader->getSampleRate() == outputSampleRate))   // VALLEY_SRC_PASS 1: misma frecuencia, sin cambio de velocidad: copia exacta
        resamplerAudioReader    = std::make_unique<LagrangeResamplerReader> (std::move (loopReader), outputSampleRate);]=] "lectura directa sin conversión")
        file(WRITE "${f}" "${c}")
        message(STATUS "Valley S.: parche aplicado a tracktion_WaveNode.cpp (lectura directa)")
    endif()
endfunction()

function(valley_patch_tracktion te_dir)
    valley_check_tracktion_version("${te_dir}")
    valley_patch_src("${te_dir}")
    valley_patch_plugin_guard("${te_dir}")
    valley_patch_moved_parameters("${te_dir}")
    valley_patch_guest_track("${te_dir}")
    valley_patch_fourosc("${te_dir}")
    valley_patch_crash_tracer("${te_dir}")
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

    valley_patch_src_passthrough("${te_dir}")
    valley_patch_render_offset("${te_dir}")
    valley_patch_track_output("${te_dir}")
    valley_patch_fade_curve("${te_dir}")
endfunction()
