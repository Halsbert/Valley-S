/*
    Ventana de Percuspín: su página (Percuspin.html, tal cual) dentro de Valley S., con Resources/Percu/PercuBridge.js,
    que la conecta con el instrumento de la pista. Igual que la de Kickopotamus (UI/KickEditor.cpp).
*/
#include "Engine/Kick/KickSamples.h"
#include "Engine/Percu/Percuspin.h"
#include "UI/AudioDrop.h"
#include "UI/SampleTransfer.h"
#include "UI/WebPage.h"
#include "BinaryData.h"

namespace valley::percu
{
namespace
{
    const juce::Colour background (0xff1b1f22);

    /** Percuspin.html con lo que comparten las tres páginas (las muestras) y su puente. */
    const juce::String& pageHtml()
    {
        static const auto page = []
        {
            const auto scripts = webpage::keysScript() + juce::String::fromUTF8 (BinaryData::SampleBridge_js, BinaryData::SampleBridge_jsSize) + "\n"
                               + juce::String::fromUTF8 (BinaryData::PercuBridge_js, BinaryData::PercuBridge_jsSize);
            return webpage::withScript (BinaryData::Percuspin_html, BinaryData::Percuspin_htmlSize, scripts.toRawUTF8(), (int) scripts.getNumBytesAsUTF8());
        }();
        return page;
    }

    juce::var object (std::initializer_list<std::pair<const char*, juce::var>> items)
    {
        auto* o = new juce::DynamicObject();
        for (auto& [id, value] : items) o->setProperty (id, value);
        return juce::var (o);
    }

    //==============================================================================
    class PercuEditor  : public te::Plugin::EditorComponent,
                         public AudioDropTarget,
                         private juce::Timer
    {
    public:
        explicit PercuEditor (Percuspin& p)  : plugin (p), keep (&p)
        {
            constrainer.setMinimumSize (900, 560);
            setOpaque (true);

           #if JUCE_WEB_BROWSER
            const juce::String title = plugin.getName();
            auto options = webpage::options ("Percuspin", background);   // ahí se quedan los sonidos propios y los ajustes de la página

            if (juce::WebBrowserComponent::areOptionsSupported (options))
            {
                pageState = plugin.getKitJson();
                lastPad = plugin.getSelectedPad();

                const auto number = [] (const juce::var& v, const char* id, double def) { return (double) v.getProperty (id, def); };

                options = webpage::withKeys (options)
                    .withResourceProvider ([this] (const juce::String& path) -> std::optional<juce::WebBrowserComponent::Resource>
                    {
                        if (path.startsWith ("/muestra/"))
                            return kick::sampleResource (path, plugin.getSamplesFolder());

                        if (path != "/" && path != "/index.html")
                            return std::nullopt;

                        return webpage::html (pageHtml());
                    })
                    .withInitialisationData ("percu", webpage::asciiJson (pageState))
                    .withInitialisationData ("preset", plugin.getPresetIndex())
                    .withInitialisationData ("tempo", plugin.getBpm())
                    .withInitialisationData ("pad", lastPad)
                    .withEventListener ("percu:kit", [this] (const juce::var& v)
                    {
                        // Si mientras tanto ha cambiado en Valley (una capa soltada, deshacer), la página aún no lo sabía:
                        // su cambio lleva el kit de antes y lo borraría. Se queda el de Valley, que ya le llega o le llegará
                        if ((int) v.getProperty ("n", 0) != sentTurn || plugin.getKitJson() != pageState)
                            return;

                        const auto json = v.getProperty ("json", {}).toString();
                        pageState = json;
                        plugin.setKitJson (json, (int) v.getProperty ("preset", -1), false);
                    })
                    .withEventListener ("percu:pad", [this] (const juce::var& v)
                    {
                        lastPad = juce::jlimit (0, numPads - 1, (int) v.getProperty ("pad", 0));
                        plugin.selectPad (lastPad);
                    })
                    .withEventListener ("percu:hit", [this, number] (const juce::var& v)   { plugin.auditionHit ((int) number (v, "pad", 0), (float) number (v, "vel", 1)); })
                    .withEventListener ("percu:note", [this, number] (const juce::var& v)  { plugin.auditionNote ((int) number (v, "pad", 0), (int) number (v, "tr", 0), (float) number (v, "vel", 1)); })
                    .withEventListener ("percu:roll", [this, number] (const juce::var& v)  { plugin.auditionRoll ((int) number (v, "pad", 0)); })
                    .withEventListener ("percu:pattern", [this, number] (const juce::var& v)
                    {
                        plugin.setPreviewLoop ((bool) v.getProperty ("on", false), (uint32_t) number (v, "kickSteps", 0), (uint32_t) number (v, "snareSteps", 0),
                                               (bool) v.getProperty ("kick", false), (bool) v.getProperty ("snare", false), (float) number (v, "vel", 1));
                    })
                    .withEventListener ("percu:monitor", [this, number] (const juce::var& v)  { plugin.setPreviewMonitor ((int) number (v, "band", 0), (float) number (v, "vol", 1)); })
                    .withEventListener ("percu:dropat", [this] (const juce::var& v)           { putDropped ((int) v.getProperty ("pad", -1)); })
                    .withEventListener ("kick:upload", [this] (const juce::var& v)            { uploads.begin (v); })
                    .withEventListener ("kick:data", [this] (const juce::var& v)              { uploads.receive (v, plugin.getName()); })
                    .withEventListener ("percu:ready", [this] (const juce::var&)
                    {
                        ready = true;
                        getProperties().set ("pageReady", true);   // para la autoprueba
                        juce::Logger::writeToLog (plugin.getName() + ": ventana lista");
                    });

                browser = std::make_unique<webpage::Browser> (options, title);
                addAndMakeVisible (*browser);
                browser->goToURL (juce::WebBrowserComponent::getResourceProviderRoot());
            }
           #endif

            if (browser == nullptr)
            {
                message.setText (webpage::missingEngineText (plugin.getName(), txt ("El instrumento suena igual: los kits se pueden elegir en su dispositivo, abajo.")),
                                 juce::dontSendNotification);
                message.setJustificationType (juce::Justification::centred);
                message.setColour (juce::Label::textColourId, juce::Colour (0xffebe6d6));
                addAndMakeVisible (message);
            }

            for (int i = 0; i < numPads; ++i)
                lastHits[(size_t) i] = plugin.getLastHit (i).count;

            lastTempo = plugin.getBpm();
            const auto size = webpage::sizeOnScreen ({ 1420, 900 }, { 900, 560 }, { 40, 90 });
            setSize (size.x, size.y);
            startTimerHz (60);
        }

        ~PercuEditor() override
        {
            stopTimer();
            plugin.setPreviewLoop (false, 0, 0, false, false, 1.0f);   // al cerrar la ventana se para la escucha
        }

        bool allowWindowResizing() override                                 { return true; }
        bool isEditorResizable() override                                   { return true; }
        juce::ComponentBoundsConstrainer* getBoundsConstrainer() override   { return &constrainer; }
        void paint (juce::Graphics& g) override                             { g.fillAll (background); }

        void resized() override
        {
           #if JUCE_WEB_BROWSER
            if (browser != nullptr)
                browser->setBounds (getLocalBounds());
           #endif

            message.setBounds (getLocalBounds().reduced (60));
        }

        // Un clip del arreglo: los pads los tiene la página, así que ella dice en cuál cae
        double getMaxSeconds() const override                               { return kick::SampleStore::maxSeconds; }

        void audioOver (juce::Point<int> p, bool over) override
        {
            if (over || showingDrop)
                emit ("percu:over", object ({ { "on", over }, { "x", p.x / (double) juce::jmax (1, getWidth()) }, { "y", p.y / (double) juce::jmax (1, getHeight()) } }));

            showingDrop = over;
        }

        bool audioDropped (const AudioPiece& piece, juce::Point<int> p, juce::String& error) override
        {
            if (! ready)
                return plugin.addSampleLayer (plugin.getSelectedPad(), piece, error);

            dropped = std::make_unique<AudioPiece> (piece);
            emit ("percu:drop", object ({ { "x", p.x / (double) juce::jmax (1, getWidth()) }, { "y", p.y / (double) juce::jmax (1, getHeight()) } }));
            return true;
        }

    private:
        Percuspin& plugin;
        te::Plugin::Ptr keep;
       #if JUCE_WEB_BROWSER
        std::unique_ptr<webpage::Browser> browser;
       #else
        std::unique_ptr<juce::Component> browser;
       #endif
        juce::Label message;
        juce::ComponentBoundsConstrainer constrainer;
        juce::String pageState;   // el kit que tiene la página (lo último que mandó o que se le mandó)
        int sentTurn = 0;         // cuántos se le han mandado: la página contesta con el último que ha puesto
        int lastPad = 0;
        std::array<uint32_t, numPads> lastHits {};
        double lastTempo = 0;
        bool ready = false, showingDrop = false, selectLast = false;   // selectLast: enseñar la capa recién añadida
        std::unique_ptr<AudioPiece> dropped;                           // espera a que la página diga en qué pad
        kick::SampleUploads uploads;                                   // audio que llega de la página, a trozos

        void putDropped (int pad)
        {
            const auto piece = std::move (dropped);
            juce::String error;

            if (piece == nullptr)
                return;

            selectLast = plugin.addSampleLayer (pad >= 0 ? pad : plugin.getSelectedPad(), *piece, error);

            if (! selectLast)
                emit ("percu:say", object ({ { "text", error.toUpperCase() } }));
        }

        void emit (const char* id, const juce::var& v)
        {
           #if JUCE_WEB_BROWSER
            if (browser != nullptr)
                browser->emitEventIfBrowserIsVisible (id, v);
           #else
            juce::ignoreUnused (id, v);
           #endif
        }

        void timerCallback() override
        {
            if (! ready)
                return;

           #if JUCE_WEB_BROWSER
            browser->syncKeys();
           #endif

            // Cada golpe (nota MIDI o escucha): la luz de su pad, el puercoespín y el cursor
            juce::Array<juce::var> hits;

            for (int i = 0; i < numPads; ++i)
            {
                const auto h = plugin.getLastHit (i);

                if (h.count != std::exchange (lastHits[(size_t) i], h.count))
                    hits.add (object ({ { "pad", i }, { "vel", h.velocity }, { "dur", h.seconds } }));
            }

            if (! hits.isEmpty())
                emit ("percu:hits", object ({ { "list", hits } }));

            // Tempo del proyecto
            if (const double bpm = plugin.getBpm(); bpm > 0 && std::abs (bpm - lastTempo) > 1.0e-6)
            {
                lastTempo = bpm;
                emit ("percu:tempo", object ({ { "bpm", bpm } }));
            }

            // El kit ha cambiado fuera de la ventana (preset en el dispositivo, un clip soltado, deshacer...)
            const auto json = plugin.getKitJson();

            if (json != pageState)
            {
                pageState = json;
                lastPad = plugin.getSelectedPad();
                emit ("percu:setKit", object ({ { "json", webpage::asciiJson (json) }, { "preset", plugin.getPresetIndex() }, { "pad", lastPad },
                                                { "sel", std::exchange (selectLast, false) }, { "n", ++sentTurn } }));
            }

            // Pad elegido en el dispositivo
            if (const int pad = plugin.getSelectedPad(); pad != lastPad)
            {
                lastPad = pad;
                emit ("percu:selectPad", object ({ { "pad", pad } }));
            }
        }

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PercuEditor)
    };
}

std::unique_ptr<te::Plugin::EditorComponent> Percuspin::createEditor()
{
    return std::make_unique<PercuEditor> (*this);
}
}
