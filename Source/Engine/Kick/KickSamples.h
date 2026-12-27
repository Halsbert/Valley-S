#pragma once

#include "Engine/ClipAudio.h"
#include "Engine/Kick/KickCore.h"

#include <mutex>

namespace valley::kick
{
    /** El audio de las capas MUESTRA de Kickopotamus y Suricaja. Como las muestras de Grillo: una carpeta común
        (Documentos/Valley S/Muestras) y, al guardar un proyecto, una copia de las que usa junto a él («<proyecto> -
        Audio/Muestras»), para poder llevárselo a otro ordenador. Una muestra nunca cambia: otro audio es otra muestra.
        Solo se usa en el hilo de la interfaz. */
    class SampleStore
    {
    public:
        static constexpr double maxSeconds = 8.0;       // como la página

        static SampleStore& get();

        /** La muestra con su tono y su pico; vacía si no está. projectFolder: dónde más buscarla. */
        std::shared_ptr<const Sample> load (const juce::String& id, const juce::File& projectFolder);
        /** Falso si no se ha podido guardar (en esta sesión suena igual). */
        bool add (const juce::String& id, std::vector<float> left, std::vector<float> right, double sampleRate, double longest = maxSeconds);

        /** Sube cada vez que llega una muestra: quien esperaba alguna vuelve a buscarla. */
        uint32_t getRevision() const                    { return revision; }

        juce::File getFolder() const;
        static juce::File projectSamples (const juce::File& project);
        /** Copia las que falten en la carpeta de un proyecto. Devuelve cuántas no ha podido. */
        int copyTo (const juce::File& projectFolder, const juce::StringArray& ids);

    private:
        std::map<juce::String, std::weak_ptr<const Sample>> loaded;
        std::map<juce::String, std::shared_ptr<const Sample>> unsaved;   // las que no se han podido escribir
        uint32_t revision = 1;

        static juce::String fileName (const juce::String& id);
        juce::File find (const juce::String& id, const juce::File& projectFolder) const;
    };

    /** El JSON de un bombo con una capa MUESTRA más al final, sin tocar ni un decimal del resto (como B.newPart de la
        página). Vacío si el texto no es un bombo. */
    juce::String withSampleLayer (const juce::String& kickJson, const juce::String& sampleId, const juce::String& name, bool caja);
}
