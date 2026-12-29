#pragma once

#include "Chameleon.h"

/*
    La biblioteca de Chameleon: instrumentos libres que se bajan de uno en uno, y los que haya en Documentos/Valley S/Chameleon.

    El catálogo (Resources/Chameleon/Library.json, hecho con Tests/Chameleon/catalogo.py) apunta a una versión fija de cada repositorio: no cambia por su cuenta.
    Solo se conecta cuando se pide un instrumento. Las muestras que comparten dos instrumentos se bajan una vez.
*/
namespace valley::chameleon
{
    struct LibraryItem
    {
        juce::String name, group, path, by, license, set, base;     // path: del SFZ, dentro de su librería; base: de dónde se baja
        int files = 0;
        juce::int64 bytes = 0;
        juce::File local;                                           // el SFZ o el .chameleon en el disco
        bool own = false;                                           // no es del catálogo: lo ha puesto o guardado el usuario
        bool isHere() const                     { return local.existsAsFile(); }
    };

    class Library
    {
    public:
        Library();
        ~Library();

        /** El catálogo entero. */
        static const std::vector<LibraryItem>& catalogue();
        /** Los que ha puesto o guardado el usuario en la carpeta. */
        static std::vector<LibraryItem> own();
        static juce::StringArray groups();

        struct Download
        {
            enum State { waiting, running, done, failed, cancelled };
            LibraryItem item;
            std::atomic<int> state { waiting }, finished { 0 }, total { 0 };
            std::atomic<juce::int64> bytes { 0 };
            std::atomic<bool> stop { false };
            juce::String error;                                     // se mira después de failed
        };
        std::shared_ptr<Download> start (const LibraryItem&);
        std::shared_ptr<Download> find (const LibraryItem&) const;

        /** Un trozo de dirección, con lo que haga falta en %XX; las barras se quedan. */
        static juce::String escaped (const juce::String& path);

    private:
        void run (Download&);
        bool fetch (Download&, const juce::String& path, const juce::File& to, juce::MemoryBlock* memory);
        juce::ThreadPool files { juce::ThreadPoolOptions().withThreadName ("Bajar muestras").withNumberOfThreads (6) },
                         items { juce::ThreadPoolOptions().withThreadName ("Bajar instrumentos").withNumberOfThreads (1) };
        std::vector<std::shared_ptr<Download>> downloads;           // hilo de la interfaz
    };
}
