#pragma once

#include "Engine/ClipAudio.h"
#include "Engine/Effects/Effects.h"
#include "Engine/GuestHost.h"
#include "Engine/Kick/Kickopotamus.h"
#include "OriginVariation.h"

/*
    ORIGIN, el instrumento: el motor de OriginEngine.h dentro de Valley. Su ventana está en UI/Origin2.

    Por dentro sigue siendo «origin2» («valleyOrigin2» en los proyectos): fue el segundo, y el primero («valleyOrigin») se borró el 29-12-2026.
    Los parámetros salen de OriginParams.cpp y se guardan por su id. Las tablas de onda, el audio de los granos, el A/B y el preset
    cargado van en el estado del instrumento, así que también viajan con el proyecto y se deshacen.
*/
namespace valley { class AudioEngine; }

namespace valley::origin2
{
    std::vector<fx::ParamSpec> makeSpecs();

    class Origin2 final  : public fx::Effect,
                           public kick::SampleUser,
                           public GuestHost
    {
    public:
        static constexpr const char* xmlTypeName = "valleyOrigin2";
        static const char* getPluginName()                      { return "ORIGIN"; }

        explicit Origin2 (te::PluginCreationInfo);
        ~Origin2() override;

        juce::String getName() const override                   { return getPluginName(); }
        juce::String getPluginType() override                   { return xmlTypeName; }
        juce::String getShortName (int) override                { return getPluginName(); }
        bool isSynth() override                                 { return true; }
        bool takesMidiInput() override                          { return true; }
        bool takesAudioInput() override                         { return false; }
        bool producesAudioWhenNoAudioInput() override           { return true; }
        bool noTail() override                                  { return false; }
        double getTailLength() const override;
        /** El suyo, y lo que retrasen los efectos que lleve dentro. */
        int latencyInSamples() const override                   { return Engine::latency + late; }
        bool canSleep() const override                          { return false; }
        void midiPanic() override;
        void reset() override;
        void deinitialise() override;
        void initialiseFully() override;
        void initialiseWithoutStopping (const te::PluginInitialisationInfo&) override;
        void trackPropertiesChanged() override;
        void flushPluginStateToValueTree() override;
        void applyToBuffer (const te::PluginRenderContext&) override;
        void restorePluginStateFromValueTree (const juce::ValueTree&) override;
        std::unique_ptr<EditorComponent> createEditor() override;       // en UI/Origin2/OriginEditor.cpp
        static inline AudioEngine* owner = nullptr;                     // lo necesita la ventana (gestos, ajustes, pista elegida)

        //==============================================================================
        // Todo lo que sigue, desde el hilo de la interfaz.

        /** La tabla de un oscilador, por su nombre interno («basic»). Si no está hecha todavía, se calcula aparte y entra cuando esté. */
        juce::String getTableId (int oscillator) const;
        void setTableId (int oscillator, const juce::String& id);
        /** La que suena, para dibujarla. */
        std::shared_ptr<const Table> getTable (int oscillator) const    { return shown[(size_t) oscillator]; }
        bool isLoadingTable (int oscillator) const;
        /** Espera a que estén todas, y también el audio de los granos (para las pruebas). */
        void finishLoading();

        // ── El audio de los granos
        static constexpr double maxSampleSeconds = 60.0;
        /** Uno de fábrica, por su nombre interno («choir»), o una muestra suya: «identificador|nombre». */
        juce::String getTextureId (int oscillator) const;
        void setTextureId (int oscillator, const juce::String&);
        static bool isSample (const juce::String& textureId)    { return textureId.containsChar ('|'); }
        /** Cómo se llama en pantalla. */
        static juce::String textureName (const juce::String& textureId);
        /** Pone un audio suyo en un oscilador, que pasa a Granular. Un solo paso de deshacer. */
        bool setSample (int oscillator, const AudioPiece&, juce::String& error);
        /** Dónde entra lo que se suelta sin decir en cuál: el primer Granular encendido o, si no hay, el primero apagado. */
        int getDropOscillator() const;
        /** El que suena, para dibujarlo: vacío mientras se prepara o si no está. */
        std::shared_ptr<const Texture> getTexture (int oscillator) const    { return shownTexture[(size_t) oscillator]; }
        bool isTextureMissing (int oscillator) const;
        /** Oír el audio de un oscilador tal cual, sin el sinte: cuatro segundos como mucho. Si todavía se está preparando, en cuanto esté. */
        void audition (int oscillator);
        void stopAudition();
        bool isAuditioning() const                              { return listening.load (std::memory_order_relaxed); }
        /** Vuelve a mirar qué muestras se pueden soltar (o si ha aparecido una que faltaba). */
        void refreshSamples()                                   { for (int o = 0; o < numOscs; ++o) refreshTexture (o); }
        /** Cuántas muestras suyas siguen en memoria (para las pruebas). */
        int getNumKept() const                                  { return (int) kept.size(); }
        juce::StringArray getSampleIds() const override;

        // ── Efectos de la biblioteca metidos en la cadena, los de Valley y los VST3 (OriginInserts.cpp). Cada uno es un plugin entero que se guarda dentro del estado de este: viaja
        // con el proyecto y con el preset, y ponerlo y quitarlo se deshace
        /** El que hay en ese sitio, o nada. */
        te::Plugin* getInsert (int i) const;
        te::Plugin::Array getGuests() const override;
        /** Cómo se llama un efecto de la cadena; en los sitios, el que haya dentro. */
        juce::String getFxName (int kind) const;
        /** Mete uno de los de Valley (su xmlType) o un VST3: el último de la cadena, por el carril A y encendido; o, con `instead`, en lugar del que haya en ese sitio. Un paso de
            deshacer. Da en qué sitio, o −1 y por qué no. */
        int addInsert (const juce::String& xmlType, juce::String& error, int instead = -1);
        int addInsert (const juce::PluginDescription&, juce::String& error, int instead = -1);
        /** Lo quita, con las rutas de la matriz que lo movían. */
        void removeInsert (int i);
        /** Lo que retrasa el sonido, en muestras. */
        int getInsertLatency (int i) const;
        /** Si ese plugin no está en este ordenador o ha fallado: deja pasar el sonido tal cual. */
        static bool isMissing (te::Plugin&);

        /** Un mando de uno de ellos que mueve la matriz: lo que hay detrás de «Insert Control 1» a 8. */
        struct GuestKnob { int insert = -1; te::AutomatableParameter::Ptr param; };
        const GuestKnob& getGuestKnob (int t) const             { return knobs[(size_t) t]; }
        /** El destino de la matriz que mueve ese mando. Si no tiene y `create`, se le da uno libre, dentro del paso de deshacer que esté abierto. noDest: no quedan, o no tiene. */
        int destFor (int insert, const te::AutomatableParameter&, bool create);
        /** Si la matriz lo puede mover: los que van de uno en uno (un interruptor, un modo), no. */
        static bool canModulate (te::AutomatableParameter&);
        /** Cómo se llama un destino de la matriz; los de fuera, por el nombre de su mando. */
        juce::String getDestName (int dest) const;

        /** Varios mandos a la vez, en un solo paso de deshacer (o dentro del que ya está abierto). */
        void setMany (const std::vector<std::pair<int, float>>&, const juce::String& undoName, bool newStep = true);

        // ── Lo dibujado en cada LFO (para la forma Drawn)
        using Shape = LfoCurve;
        Shape getShape (int lfo) const;
        /** Un solo paso de deshacer, o dentro del que ya está abierto. */
        void setShape (int lfo, const Shape&, bool newStep = true);
        /** Cualquiera de las otras formas, en los puntos justos: para empezar a dibujar desde ella. */
        static Shape shapeOf (int lfoShape);

        // ── Lo dibujado en cada filtro (para el modelo Drawn)
        FilterDrawing getFilterDrawing (int filter) const;
        void setFilterDrawing (int filter, const FilterDrawing&, bool newStep = true);

        /** Cómo se llama cada macro («Macro 1» si no se le ha puesto nombre). */
        juce::String getMacroName (int macro) const;
        void setMacroName (int macro, const juce::String&);

        /** 0: 2x. 1: 4x. 2: 2x al tocar y 4x al exportar. */
        int getQuality() const                                  { return juce::jlimit (0, 2, (int) state.getProperty (ids::quality, 0)); }
        void setQuality (int);

        // ── Presets
        /** El sonido entero: solo lo que no está como de serie. whole: también con el estado de los VST3 que lleve dentro; sin él vale para saber si algo ha cambiado. */
        juce::var makePatch (bool whole = true) const;
        /** Pone ese sonido en un solo paso de deshacer. false si no es un sonido de ORIGIN; `note` cuenta lo que no se ha podido poner. */
        bool applyPatch (const juce::var&, const juce::String& undoName, juce::String& note);
        /** Lo mismo, y se queda como el preset cargado (el nombre y a qué se vuelve con Compare). */
        bool loadPreset (const juce::var&, juce::String& note);
        juce::String getPresetName() const                      { return state.getProperty (ids::presetName, "Init").toString(); }
        void setPresetName (const juce::String&);
        /** Si se ha tocado algo desde que se cargó. */
        bool isEdited() const;

        // ── Variaciones: siempre salen del mismo original, así que con la misma receta sale lo mismo (OriginVariation.h)
        Recipe getRecipe() const;
        /** Cambia la receta sin tocar el sonido, para la próxima: no cuenta como cambio, ni se deshace. */
        void setRecipe (const Recipe& r)                        { storeRecipe (r, nullptr); }
        /** Si lo que suena es la última variación, sin retocar. */
        bool isVaried() const;
        /** Un paso de deshacer. Si lo que suena es una variación, sale del original de esa; si se ha retocado, de lo que hay. Tarda unas décimas. */
        void vary (const Recipe&);
        void backToOriginal();

        // ── A/B: dos sonidos en la misma pista. Compare: oír un momento el preset como estaba
        bool isOnB() const                                      { return (bool) state.getProperty (ids::onB, false); }
        void chooseSlot (bool b);
        void copyToOtherSlot();
        juce::String makeSlot() const;
        bool isComparing() const                                { return state.hasProperty (ids::beforeCompare); }
        void compare (bool on);

        const Display& getView() const                          { return view; }
        double getRate() const                                  { return rate; }

        struct ids
        {
            static inline const juce::Identifier table[numOscs] { "oscATable", "oscBTable", "oscCTable" }, texture[numOscs] { "oscATexture", "oscBTexture", "oscCTexture" }, quality { "originQuality" }, presetName { "originPreset" },
                                                 presetPatch { "originPresetPatch" }, macros { "originMacros" }, shapes { "originLfoShapes" }, drawings { "originFilterDrawings" }, onB { "originOnB" }, otherSlot { "originOtherSlot" }, beforeCompare { "originBeforeCompare" },
                                                 recipe { "originRecipe" }, original { "originOriginal" }, variation { "originVariation" },
                                                 insert { "ORIGININSERT" }, slot { "slot" }, knobs { "originKnobs" }, held { "held" }, touched { "touched" };
        };

    private:
        void prepare (double, int) override;
        void clear() override                                   { panic.store (true); }
        void process (float*, float*, int, const fx::BlockInfo&) override;
        void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override;
        void valueTreeChildAdded (juce::ValueTree&, juce::ValueTree&) override;
        void valueTreeChildRemoved (juce::ValueTree&, juce::ValueTree&, int) override;
        void refreshShapes();
        void refreshDrawings();
        void refreshTable (int oscillator);
        void refreshTexture (int oscillator);
        void publishTexture (int oscillator, std::shared_ptr<const Texture>);

        // ── Los de dentro
        struct Insert;
        struct Chain;
        struct ContentChange;
        /** Se pone al día con lo que hay en el estado. */
        void refreshInserts();
        void refreshKnobs();
        /** Hace la lista con lo que hay y se la da al audio. restart: si cambia el retardo, que Valley lo vuelva a compensar. */
        void handInserts (bool restart);
        void startInserts();
        void collectChains();
        juce::ValueTree insertTree (int i) const;
        int putInsert (te::Plugin::Ptr, int instead, juce::String& error);
        /** Olvida lo que lo movía desde la matriz. */
        void releaseKnobs (int insert);
        juce::String knobText() const                           { return state.getProperty (ids::knobs, {}).toString(); }
        /** Los de dentro, para el preset. whole: con el estado entero de los VST3 (hay que pedírselo); si no, solo lo que hace falta para saber si han cambiado. */
        juce::var insertsPatch (bool whole) const;
        void applyInserts (const juce::var& patch, juce::String& note);
        void settleInserts();                                   // recién cargado: lo que hay ahora es lo de partida

        /** Lo que distingue un sonido de otro, en texto. */
        static juce::String soundText (const juce::var& patch);
        /** El del preset cargado: se mira varias veces por segundo, así que solo se lee cuando cambia. */
        mutable juce::String readPreset, readPresetSound;
        void storeRecipe (const Recipe&, juce::UndoManager*);
        void renderAudition (float*, float*, int);

        Engine engine;
        Display view;
        std::array<float, numParams> now {};
        std::array<std::pair<int, int>, numFilters> switched { std::pair { -1, 0 }, { -1, 0 } };      // el modelo de cada filtro y las muestras que le quedan a su Morph de ir en seco
        std::atomic<bool> panic { false };
        std::array<Midi, 1024> events;
        int numEvents = 0, nextEvent = 0, blockPosition = 0;
        std::atomic<int> quality { 0 };

        /** La tabla que tiene que sonar. Las de fábrica no se borran nunca: el audio puede seguir con la anterior. */
        std::array<std::atomic<int>, numOscs> chosen {};
        std::array<std::atomic<const Table*>, numOscs> wanted {};
        std::array<std::shared_ptr<const Table>, numOscs> shown;

        /** Un audio para los granos, hecho o por hacer. */
        struct Grains;
        std::array<std::shared_ptr<Grains>, numOscs> grains;
        juce::CriticalSection grainsLock;                       // entre la interfaz y quien prepara el audio: el hilo de audio no lo toca
        std::array<std::atomic<const Texture*>, numOscs> wantedTexture {};
        std::array<std::shared_ptr<const Texture>, numOscs> shownTexture;
        /** Las muestras propias no se pueden borrar mientras un grano las lea: se apuntan aquí y el audio tacha la que ya ha soltado. */
        struct Kept { std::shared_ptr<const Texture> texture; bool leaving = false; };
        std::vector<Kept> kept;
        std::array<std::atomic<const Texture*>, 16> leaving {};

        // La escucha de una muestra: la interfaz la pide y el audio la coge; mientras suena, no se borra
        std::atomic<const Texture*> heardNext { nullptr };
        std::atomic<int> heardSerial { 0 };
        std::atomic<bool> listening { false };
        const Texture* heard = nullptr;
        int heardSeen = 0, heardLeft = 0;
        double heardAt = 0;
        float heardGain = 0;
        int waitingToHear = -1;

        struct Loader;
        juce::SharedResourcePointer<Loader> loader;

        std::array<std::shared_ptr<Insert>, numInserts> inserts;
        std::array<GuestKnob, numGuestKnobs> knobs;
        bool running = false;                                   // entre initialise y deinitialise
        int late = 0;                                           // lo que retrasan entre todos
        /** La lista que tiene que sonar. Las de antes no se borran hasta que el audio dice que las ha soltado (las tacha de `goneChains`). */
        std::atomic<GuestList*> wantedChain { nullptr };
        std::vector<std::shared_ptr<Chain>> chains;
        std::array<std::atomic<GuestList*>, 8> goneChains {};
        /** Para que cada uno sepa la hora de la canción y las notas: solo durante applyToBuffer. */
        const te::PluginRenderContext* context = nullptr;
        juce::int64 clock = 0;                                  // muestras tocadas hasta el principio del bloque
        struct Heard { juce::int64 at = -1; juce::uint8 bytes[3] {}; int size = 0; };
        std::array<Heard, 256> heardNotes {};
        unsigned numHeard = 0;

        JUCE_DECLARE_WEAK_REFERENCEABLE (Origin2)
        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Origin2)
    };

    /** Las formas de LFO guardadas: las de fábrica y las del usuario, en Documentos/Valley S/ORIGIN/LFO Shapes. */
    struct LfoShapes
    {
        struct Item { juce::String name, group; LfoCurve shape; juce::File file; };
        static const std::vector<Item>& factory();
        static juce::File folder();
        static std::vector<Item> user();
        static constexpr const char* extension = ".lfo";
        static bool write (const juce::File&, const LfoCurve&, juce::String& error);
    };

    void registerOrigin2 (te::Engine&, AudioEngine&);

    /** Los presets: los de fábrica (Resources/Origin/Origin2Presets.json) y los del usuario, en Documentos/Valley S/ORIGIN. */
    struct Presets
    {
        struct Item { juce::String name, category, about; juce::var patch; juce::File file; };
        static const std::vector<Item>& factory();
        static juce::File folder();
        static std::vector<Item> user();
        static constexpr const char* extension = ".origin";
        /** Lee un archivo de preset. Las muestras que traiga dentro pasan al almacén de Valley, y no se quedan en el sonido. */
        static juce::var read (const juce::File&, juce::String& error);
        /** Con las muestras que use, dentro (FLAC de 24 bits): así suena igual en otro ordenador. projectSamples: dónde más buscarlas. */
        /** Aunque se guarde, `error` puede decir que faltaba alguna. */
        static bool write (const juce::File&, const juce::var& patch, const juce::String& name, juce::String& error, const juce::File& projectSamples = {});
        /** Por qué se puede buscar: lo que el sonido lleva de verdad («Granular», «Sub», «Mono»…), sacado de sus mandos. */
        static juce::StringArray tagsOf (const juce::var& patch);
    };
}
