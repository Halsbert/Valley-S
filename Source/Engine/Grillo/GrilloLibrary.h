#pragma once

#include "Common.h"
#include "GrilloProject.h"

#include <map>
#include <mutex>

namespace valley::grillo
{
    inline juce::String utf8 (const std::string& s)     { return juce::String::fromUTF8 (s.data(), (int) s.size()); }

    /** Las muestras de Grillo. Como en el original, hay una biblioteca común a todos los proyectos: aquí es una
        carpeta (Documentos/Valley S/Grillo) con el audio y la ficha de cada una. Al guardar un proyecto, las que usa
        se copian también a su carpeta de audio, para poder llevárselo a otro ordenador.

        Las de fábrica no ocupan sitio: se sintetizan la primera vez que hacen falta. */
    class Library
    {
    public:
        static Library& get();

        /** La muestra, ya analizada; vacía si no está. projectFolder: dónde más buscarla (ver projectSamples). */
        SamplePtr load (const juce::String& id, const juce::File& projectFolder);

        /** Añade o cambia una muestra: la guarda en la biblioteca. info es su ficha (el JSON del original). */
        bool add (const juce::String& id, const juce::String& info, std::vector<float> left, std::vector<float> right, double sampleRate);
        bool setInfo (const juce::String& id, const juce::String& info);
        /** A la papelera de reciclaje. */
        void remove (const juce::String& id);

        /** Fichas de todas las muestras, en una lista JSON. */
        juce::String getList (const juce::File& projectFolder);
        juce::String getName (const juce::String& id, const juce::File& projectFolder);
        /** Cambia cada vez que se añade, se cambia o se borra una. */
        uint32_t getRevision() const                    { return revision.load(); }

        /** Suelta de la memoria las que ya no usa nadie. */
        void releaseUnused();

        juce::File getFolder() const;
        /** Carpeta de las muestras de un proyecto de Valley («<proyecto> - Audio/Grillo»). */
        static juce::File projectSamples (const juce::File& project);
        /** Copia a la carpeta de un proyecto las que todavía no estén. Devuelve cuántas no ha podido. */
        int copyTo (const juce::File& projectFolder, const juce::StringArray& ids);

        /** El proyecto con el que arranca Grillo. */
        static juce::String getDemoProject();

    private:
        Library();

        struct Factory { juce::String info; };
        std::map<juce::String, Factory> factory;
        bool factoryReady = false;

        std::recursive_mutex lock;
        std::map<juce::String, SamplePtr> loaded;
        std::atomic<uint32_t> revision { 1 };

        void loadFactory();
        static juce::String fileName (const juce::String& id);
        juce::File find (const juce::String& id, const juce::File& projectFolder, const char* extension) const;
    };
}
