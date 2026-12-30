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
        juce::String map, font;                                     // map: el SFZ, hecho por nosotros, para muestras sueltas; font: el SoundFont del que salen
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

        /** Saca de un SoundFont sus muestras, en WAV (a «<nombre> Samples»), y un SFZ por instrumento, al lado. Los devuelve en su orden; vacío si no se puede. */
        static juce::Array<juce::File> unpack (const juce::MemoryBlock& font, const juce::File& folder, const juce::String& name, juce::String& error, const std::atomic<bool>& stop);
        /** Un .sf2 del usuario, a la carpeta de Chameleon. Si ya se sacó, no se repite. */
        static juce::Array<juce::File> unpack (const juce::File& font, juce::String& error, const std::atomic<bool>& stop);

        /** Un trozo de dirección, con lo que haga falta en %XX; las barras se quedan. */
        static juce::String escaped (const juce::String& path);

    private:
        void run (Download&);
        void runFont (Download&, const juce::File& root, const juce::File& sfz);
        bool fetch (Download&, const juce::String& path, const juce::File& to, juce::MemoryBlock* memory);
        juce::ThreadPool files { juce::ThreadPoolOptions().withThreadName ("Bajar muestras").withNumberOfThreads (6) },
                         items { juce::ThreadPoolOptions().withThreadName ("Bajar instrumentos").withNumberOfThreads (1) };
        std::vector<std::shared_ptr<Download>> downloads;           // hilo de la interfaz
    };
}
