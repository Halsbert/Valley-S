#pragma once

#include "Engine/ClipAudio.h"
#include "Engine/Effects/Effects.h"
#include "Engine/Kick/Kickopotamus.h"
#include "ChameleonEngine.h"
#include "ChameleonImport.h"
#include "ChameleonSfz.h"

/*
    Chameleon: el sampler de Valley. El motor está en ChameleonEngine.h; aquí, el instrumento: qué muestras lleva, de dónde salen y cómo se guardan.
    Su ventana está en UI/Chameleon.

    Lo corto (hasta dos minutos en total) viaja con el proyecto, como las muestras de los demás instrumentos. Una librería se queda en su carpeta y el proyecto
    guarda dónde está; se puede copiar dentro desde el menú.
*/
namespace valley { class AudioEngine; }

namespace valley::chameleon
{
    std::vector<fx::ParamSpec> makeSpecs();

    /** Lo que se guarda del instrumento, además de los mandos: las muestras y sus zonas. */
    struct Program
    {
        struct Ref
        {
            juce::String id;                                    // en el almacén de muestras (viaja con el proyecto), o
            juce::String path;                                  // un archivo: relativo a folder o entero
            juce::String name;
            bool operator== (const Ref&) const = default;
        };
        enum class Play { classic, oneShot, slice };

        juce::String name, folder;
        bool quick = true;                                      // la vista rápida: una sola muestra
        Play play = Play::classic;
        int divisions = 0;                                      // los cortes: 0, donde haya un golpe; si no, en partes iguales
        float sensitivity = 0.5f;
        std::vector<int> slices;                                // dónde empieza cada corte
        std::vector<Ref> samples;
        std::vector<Zone> zones;
        Switches switches;                                      // las teclas que cambian de articulación
        std::map<int, juce::String> switchNames;
        Made made;                                              // con qué envolvente suena como lo hicieron

        bool isEmpty() const                { return samples.empty(); }
        bool operator== (const Program&) const = default;
        juce::String text() const;
        /** Vacío si no se entiende. */
        static Program read (const juce::String&);
        /** Las zonas que oye el motor: en la vista rápida, la suya, o una por corte desde C1 (36). length: lo que mide la muestra. */
        std::vector<Zone> expanded (int length) const;
        static constexpr int firstSlice = 36;
        juce::File fileOf (const Ref&) const;
    };

    class Chameleon final  : public fx::Effect,
                             public kick::SampleUser,
                             private juce::Timer
    {
    public:
        static constexpr const char* xmlTypeName = "valleyChameleon";
        static constexpr double maxSampleSeconds = 600.0, embeddedSeconds = 120.0;
        static const char* getPluginName()                      { return "Chameleon"; }

        explicit Chameleon (te::PluginCreationInfo);
        ~Chameleon() override;

        juce::String getName() const override                   { return getPluginName(); }
        juce::String getPluginType() override                   { return xmlTypeName; }
        juce::String getShortName (int) override                { return getPluginName(); }
        bool isSynth() override                                 { return true; }
        bool takesMidiInput() override                          { return true; }
        bool takesAudioInput() override                         { return false; }
        bool producesAudioWhenNoAudioInput() override           { return true; }
        bool noTail() override                                  { return false; }
        double getTailLength() const override;
        bool canSleep() const override                          { return false; }
        void midiPanic() override                               { panic.store (true); }
        void applyToBuffer (const te::PluginRenderContext&) override;
        void restorePluginStateFromValueTree (const juce::ValueTree&) override;
        std::unique_ptr<EditorComponent> createEditor() override;       // en UI/Chameleon/ChameleonEditor.cpp
        static inline AudioEngine* owner = nullptr;

        //==============================================================================
        // Todo lo que sigue, desde el hilo de la interfaz.

        const Program& getProgram() const                       { return shown; }
        /** Un paso de deshacer. */
        void setProgram (const Program&, const juce::String& undoName, bool newStep = true);
        /** Mientras se arrastra algo: se oye y se ve, pero no se guarda. Acaba con setProgram o cancelPreview. */
        void preview (const Program&);
        void cancelPreview();

        /** Una muestra sola, en la vista rápida, con su nota ya buscada. */
        bool setSample (const AudioPiece&, juce::String& error);
        /** Añade una zona con esa muestra en esa tecla (−1: en su nota). */
        bool addSample (const AudioPiece&, int key, juce::String& error);
        void clearProgram();

        /** Cuántas veces se ha pedido escuchar o callar algo. */
        unsigned getTrials() const                              { return (unsigned) (trial.load() >> 32); }
        /** Lo que ha salido de repartir unos archivos. */
        struct ImportResult { Program program; juce::StringArray stems; std::vector<int> files; int chosen = 0, unreadable = 0; bool pitched = false; int layers = 1, takes = 1; juce::String error, note; bool canSwitch = false, asMade = false; };
        static constexpr int allArticulations = 9999;           // todas, con teclas para cambiar de una a otra
        /** Reparte archivos y carpetas por el teclado, aparte: escucharlos lleva un rato. done llega al hilo de la interfaz. */
        void import (const juce::Array<juce::File>&, int articulation, std::function<void (ImportResult)> done);
        bool isImporting() const                                { return importing != nullptr; }
        /** Lo mismo, con un SFZ. */
        void open (const juce::File& sfz, std::function<void (ImportResult)> done)    { import ({ sfz }, 0, std::move (done)); }
        /** Un SFZ, un .chameleon o un audio, y no vuelve hasta que está cargado: para las pruebas y las demostraciones (--origin-probe). */
        bool importSource (const juce::File&) override;
        /** Pone lo repartido. Si es corto, lo mete en el proyecto. */
        void apply (const ImportResult&, bool newStep = true);

        // ── Instrumentos guardados: las muestras y todos los mandos, en un archivo .chameleon y una carpeta a su lado
        static constexpr const char* extension = ".chameleon";
        static juce::File libraryFolder();
        bool save (const juce::File&, juce::String& error);
        bool load (const juce::File&, juce::String& error);

        // ── Las muestras
        std::shared_ptr<const Sample> getSample (int index) const;
        int getNumLoading() const                               { return loadingCount; }
        int getNumMissing() const;
        double getMegabytes() const;
        /** Busca las que faltan por su nombre dentro de esa carpeta. Da cuántas ha encontrado. */
        int locate (const juce::File& folder);
        /** Mete en el proyecto las que están en archivos. */
        void embed();
        bool hasExternal() const;
        juce::StringArray getSampleIds() const override;
        /** Espera a que estén todas (para exportar y para las pruebas). */
        void finishLoading();
        /** Sube cuando cambia algo de lo que se dibuja: el programa o las muestras cargadas. */
        unsigned getRevision() const                            { return revision; }

        const Display& getView() const                          { return view; }
        /** Escuchar una zona del mapa sola, en su nota, desde la ventana: suena aunque la pista elegida sea otra. −1: calla. */
        void tryZone (int zone, float velocity = 0.8f)          { trial.store ((trial.load() & ~0xffffffffull) + (1ull << 32) + ((uint64_t) (zone + 1) << 8) + (uint64_t) juce::roundToInt (velocity * 127.0f)); }
        double getRate() const                                  { return rate; }
        /** Los golpes de la muestra de la vista rápida con esa sensibilidad, o en partes iguales. */
        std::vector<int> findSlices (int divisions, float sensitivity) const;

        static inline const juce::Identifier programKey { "chameleonProgram" };

    private:
        void prepare (double, int) override;
        void clear() override                                   { panic.store (true); }
        void process (float*, float*, int, const fx::BlockInfo&) override;
        void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override;
        void timerCallback() override;

        struct Slot;
        struct Loader;
        void refresh (const Program&);
        void upgrade();
        void adopt (Program&) const;
        void collect();
        void setAll (const std::vector<float>&);
        void build();
        void publish (std::shared_ptr<const Map>);
        void tidy();
        const Map* claim();
        juce::File projectFolder() const;

        Engine engine;
        Display view;
        std::array<float, numParams> now {};
        std::atomic<bool> panic { false };
        std::atomic<uint64_t> trial { 0 };                      // lo que se escucha desde la ventana: cuántas van, la zona más uno y la fuerza
        uint64_t trialSeen = 0;
        std::array<Midi, 1024> events;
        int numEvents = 0, nextEvent = 0, blockPosition = 0;

        juce::CriticalSection lock;                             // entre la interfaz y quien exporta: el audio no lo toca
        Program shown;
        std::vector<std::shared_ptr<Slot>> slots;               // una por muestra del programa
        std::atomic<int> loadingCount { 0 };
        std::atomic<const Map*> wanted { nullptr }, using_ { nullptr }, taking { nullptr };
        std::vector<std::shared_ptr<const Map>> kept;           // el último es el de ahora
        unsigned revision = 1;
        std::shared_ptr<std::atomic<bool>> importing;           // a true, que lo deje

        juce::SharedResourcePointer<Loader> loader;

        JUCE_DECLARE_WEAK_REFERENCEABLE (Chameleon)
        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Chameleon)
    };

    void registerChameleon (te::Engine&, AudioEngine&);
}
