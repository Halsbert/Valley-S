#pragma once

#include "Common.h"

namespace valley
{
    /** Resultado de intentar abrir la salida de audio. */
    struct AudioDeviceReport
    {
        bool ok = false;
        juce::String typeName, deviceName;
        double sampleRate = 0.0;
        int bufferSize = 0;
        juce::String lastError;        // último error devuelto por el sistema
        juce::StringArray attempts;    // cada combinación probada y su resultado

        juce::String getSummary() const;
    };

    /** Describe el dispositivo que está abierto ahora mismo. */
    AudioDeviceReport describeCurrentDevice (juce::AudioDeviceManager&);

    /** Prueba combinaciones de tipo de dispositivo, salida, frecuencia y buffer
        hasta encontrar una que funcione. Nunca abre entradas (micrófono), así se
        evitan fallos por permisos.
    */
    AudioDeviceReport findWorkingAudioSetup (juce::AudioDeviceManager&);
}
