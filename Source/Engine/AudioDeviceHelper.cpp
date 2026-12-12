#include "AudioDeviceHelper.h"

namespace valley
{

juce::String AudioDeviceReport::getSummary() const
{
    if (! ok)
        return txt ("Sin salida de audio. ") + (lastError.isNotEmpty() ? lastError : txt ("Motivo desconocido."));

    return deviceName + "  (" + typeName + ")  "
         + juce::String (juce::roundToInt (sampleRate)) + " Hz, buffer "
         + juce::String (bufferSize) + " (" + juce::String (bufferSize * 1000.0 / juce::jmax (1.0, sampleRate), 1) + " ms)";
}

AudioDeviceReport describeCurrentDevice (juce::AudioDeviceManager& adm)
{
    AudioDeviceReport r;

    if (auto* d = adm.getCurrentAudioDevice())
    {
        r.ok         = true;
        r.typeName   = d->getTypeName();
        r.deviceName = d->getName();
        r.sampleRate = d->getCurrentSampleRate();
        r.bufferSize = d->getCurrentBufferSizeSamples();
    }
    else
    {
        r.lastError = txt ("No hay ningún dispositivo de salida abierto.");
    }

    return r;
}

namespace
{
    // Tipos de driver en orden de preferencia. El resto se prueba al final.
    int typePriority (const juce::String& name)
    {
        static const char* order[] = { "Windows Audio", "DirectSound", "ASIO",
                                       "CoreAudio", "ALSA", "JACK",
                                       "Windows Audio (Low Latency Mode)",
                                       "Windows Audio (Exclusive Mode)" };

        for (int i = 0; i < (int) std::size (order); ++i)
            if (name == order[i])
                return i;

        return 100;
    }

    // Las salidas virtuales (enrutadores, cámaras, cables) se prueban las últimas.
    bool looksVirtual (const juce::String& name)
    {
        for (auto* word : { "SoundGrid", "Virtual", "DroidCam", "CABLE", "VB-Audio", "Voicemeeter" })
            if (name.containsIgnoreCase (word))
                return true;

        return false;
    }
}

AudioDeviceReport findWorkingAudioSetup (juce::AudioDeviceManager& adm)
{
    AudioDeviceReport report;

    juce::Array<juce::AudioIODeviceType*> types;

    for (auto* t : adm.getAvailableDeviceTypes())
        types.add (t);

    std::stable_sort (types.begin(), types.end(), [] (auto* a, auto* b)
                      { return typePriority (a->getTypeName()) < typePriority (b->getTypeName()); });

    for (auto* type : types)
    {
        type->scanForDevices();
        auto outputs = type->getDeviceNames (false);

        if (outputs.isEmpty())
        {
            report.attempts.add (type->getTypeName() + txt (": no hay salidas."));
            continue;
        }

        // Primero la salida predeterminada, luego las físicas y por último las virtuales
        juce::StringArray ordered;
        auto def = type->getDefaultDeviceIndex (false);

        if (juce::isPositiveAndBelow (def, outputs.size()) && ! looksVirtual (outputs[def]))
            ordered.add (outputs[def]);

        for (auto& o : outputs)  if (! looksVirtual (o))  ordered.addIfNotAlreadyThere (o);
        for (auto& o : outputs)  ordered.addIfNotAlreadyThere (o);

        adm.setCurrentAudioDeviceType (type->getTypeName(), true);

        for (auto& output : ordered)
        {
            for (double rate : { 48000.0, 44100.0 })
            {
                for (int buffer : { 512, 1024 })
                {
                    juce::AudioDeviceManager::AudioDeviceSetup setup;
                    adm.getAudioDeviceSetup (setup);
                    setup.outputDeviceName = output;
                    setup.inputDeviceName = {};
                    setup.useDefaultInputChannels = false;
                    setup.inputChannels.clear();
                    setup.useDefaultOutputChannels = true;
                    setup.sampleRate = rate;
                    setup.bufferSize = buffer;

                    auto error = adm.setAudioDeviceSetup (setup, true);
                    auto label = type->getTypeName() + " / " + output + " / "
                               + juce::String (juce::roundToInt (rate)) + " Hz / " + juce::String (buffer);

                    if (error.isEmpty() && adm.getCurrentAudioDevice() != nullptr)
                    {
                        auto attempts = report.attempts;
                        report = describeCurrentDevice (adm);
                        report.attempts = attempts;
                        report.attempts.add (label + txt (" -> funciona"));
                        return report;
                    }

                    report.lastError = error.isNotEmpty() ? error : txt ("El dispositivo no se abrió.");
                    report.attempts.add (label + " -> " + report.lastError);
                }
            }
        }
    }

    report.ok = false;

    if (report.lastError.isEmpty())
        report.lastError = txt ("No se ha encontrado ninguna salida de audio en el sistema.");

    return report;
}

}
