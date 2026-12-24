/*
    Ventana de Kickopotamus: la interfaz de Bombo (Bombo.html, tal cual) dentro de Valley S. La de Suricaja es la misma
    con su página (Suricaja.html) y su puente (Resources/Caja/CajaBridge.js).

    La página va en el programa y se sirve desde dentro (sin internet). Al final se le añade
    Resources/Kick/KickBridge.js, que la conecta con Valley: el bombo que se edita va al instrumento de la
    pista, el sonido sale por Valley (por la pista y sus efectos) y cada nota MIDI anima al hipopótamo.
    En Windows usa WebView2 (el motor de Edge); en Linux, WebKitGTK.
*/
#include "Engine/Kick/Kickopotamus.h"
#include "Engine/Kick/KickSamples.h"
#include "UI/AudioDrop.h"
#include "UI/Hippo.h"
#include "UI/WebPage.h"
#include "BinaryData.h"

namespace valley::kick
{
namespace
{
    const juce::Colour background (0xff1b1f22);

    /** Bombo.html (o Suricaja.html) con el puente de Valley. */
    const juce::String& pageHtml (bool caja)
    {
        auto build = [] (const char* page, int size, const char* bridge, int bridgeSize)
        {
            // Primero lo que comparten (las muestras) y después el puente de cada uno
            const auto scripts = juce::String::fromUTF8 (BinaryData::SampleBridge_js, BinaryData::SampleBridge_jsSize) + "\n" + juce::String::fromUTF8 (bridge, bridgeSize);
            return webpage::withScript (page, size, scripts.toRawUTF8(), (int) scripts.getNumBytesAsUTF8());
        };

        static const auto bombo = build (BinaryData::Bombo_html, BinaryData::Bombo_htmlSize, BinaryData::KickBridge_js, BinaryData::KickBridge_jsSize);
        static const auto suricaja = build (BinaryData::Suricaja_html, BinaryData::Suricaja_htmlSize, BinaryData::CajaBridge_js, BinaryData::CajaBridge_jsSize);
        return caja ? suricaja : bombo;
    }

    //==============================================================================
    class KickEditor  : public te::Plugin::EditorComponent,
                        public AudioDropTarget,
                        private juce::Timer
    {
    public:
        explicit KickEditor (Kickopotamus& k)  : plugin (k), keep (&k)
        {
            constrainer.setMinimumSize (900, 560);
            setOpaque (true);

           #if JUCE_WEB_BROWSER
            const bool caja = plugin.isCaja();
            const juce::String title = plugin.getName();
            auto options = webpage::options (title, background);   // ahí se quedan los presets propios y los ajustes de la página

            if (juce::WebBrowserComponent::areOptionsSupported (options))
            {
                pageState = plugin.getKickJson();

                options = options
                    .withResourceProvider ([this, caja] (const juce::String& path) -> std::optional<juce::WebBrowserComponent::Resource>
                    {
                        if (path.startsWith ("/muestra/"))
                            return sample (juce::URL::removeEscapeChars (path.fromFirstOccurrenceOf ("/muestra/", false, false)));

                        if (path != "/" && path != "/index.html")
                            return std::nullopt;

                        return webpage::html (pageHtml (caja));
                    })
                    .withInitialisationData ("kick", webpage::asciiJson (pageState))
                    .withInitialisationData ("preset", plugin.getPresetIndex())
                    .withInitialisationData ("tempo", plugin.getBpm())
                    .withInitialisationData ("hippo", hippo::asVar())
                    .withInitialisationData ("follow", plugin.followsNotes())
                    .withEventListener ("kick:k", [this] (const juce::var& v)
                    {
                        // Si mientras tanto ha cambiado en Valley (una capa soltada, deshacer), la página aún no lo sabía:
                        // su cambio lleva el bombo de antes y lo borraría. Se queda el de Valley, que ya le llega o le llegará
                        if ((int) v.getProperty ("n", 0) != sentTurn || plugin.getKickJson() != pageState)
                            return;

                        const auto json = v.getProperty ("json", {}).toString();
                        pageState = json;
                        plugin.setKickJson (json, (int) v.getProperty ("preset", -1), false);
                    })
                    .withEventListener ("kick:hit", [this] (const juce::var& v)   { plugin.auditionHit ((int) v.getProperty ("tr", 0), (float) (double) v.getProperty ("vel", 1.0)); })
                    .withEventListener ("kick:roll", [this] (const juce::var&)    { plugin.auditionRoll(); })
                    .withEventListener ("kick:pattern", [this] (const juce::var& v)
                    {
                        plugin.setPreviewPattern ((bool) v.getProperty ("on", false), (uint32_t) (int) v.getProperty ("snare", 0),
                                                  (uint32_t) (int) v.getProperty ("kickSteps", 0), (bool) v.getProperty ("kick", false),
                                                  (bool) v.getProperty ("hat", false), (float) (double) v.getProperty ("vel", 1.0));
                    })
                    .withEventListener ("kick:loop", [this] (const juce::var& v)  { plugin.setPreviewLoop ((bool) v.getProperty ("on", false), (bool) v.getProperty ("hat", false)); })
                    .withEventListener ("kick:keys", [this] (const juce::var& v)
                    {
                        lastFollow = (bool) v.getProperty ("on", false);

                        if (lastFollow != plugin.followsNotes())
                            plugin.setFollowNotes (lastFollow);
                    })
                    .withEventListener ("kick:monitor", [this] (const juce::var& v)
                    {
                        plugin.setPreviewMonitor ((int) v.getProperty ("band", 0), (float) (double) v.getProperty ("vol", 1.0));
                    })
                    .withEventListener ("kick:upload", [this] (const juce::var& v)
                    {
                        auto u = std::make_unique<Upload>();
                        u->sampleRate = v.getProperty ("sr", 0.0);
                        u->stereo = v.getProperty ("stereo", false);
                        u->size = (juce::int64) (double) v.getProperty ("size", 0.0);
                        uploads[v.getProperty ("id", {}).toString()] = std::move (u);
                    })
                    .withEventListener ("kick:data", [this] (const juce::var& v)   { receiveData (v.getProperty ("id", {}).toString(), v.getProperty ("b64", {}).toString()); })
                    .withEventListener ("kick:ready", [this] (const juce::var&)
                    {
                        ready = true;
                        juce::Logger::writeToLog (plugin.getName() + ": ventana lista");
                    });

                browser = std::make_unique<webpage::Browser> (options, title);
                addAndMakeVisible (*browser);
                browser->goToURL (juce::WebBrowserComponent::getResourceProviderRoot());
            }
           #endif

            if (browser == nullptr)
            {
                message.setText (webpage::missingEngineText (plugin.getName(), txt ("El instrumento suena igual: los presets se pueden elegir en su dispositivo, abajo.")),
                                 juce::dontSendNotification);
                message.setJustificationType (juce::Justification::centred);
                message.setColour (juce::Label::textColourId, juce::Colour (0xffebe6d6));
                addAndMakeVisible (message);
            }

            lastHit = plugin.getLastHit().count;
            lastTempo = plugin.getBpm();
            lastFollow = plugin.followsNotes();

            const auto size = webpage::sizeOnScreen ({ 1280, 820 }, { 900, 560 }, { 40, 90 });
            setSize (size.x, size.y);
            startTimerHz (60);
        }

        ~KickEditor() override
        {
            stopTimer();
            plugin.setPreviewLoop (false, false);   // al cerrar la ventana se para la escucha
        }

        bool allowWindowResizing() override                          { return true; }
        bool isEditorResizable() override                            { return true; }
        juce::ComponentBoundsConstrainer* getBoundsConstrainer() override  { return &constrainer; }

        void paint (juce::Graphics& g) override   { g.fillAll (background); }

        // Un clip del arreglo soltado en la ventana: una capa más, como al soltar un archivo en la página
        double getMaxSeconds() const override                        { return SampleStore::maxSeconds; }

        void audioOver (juce::Point<int>, bool over) override
        {
            if (over != std::exchange (showingDrop, over))
            {
                auto* o = new juce::DynamicObject();
                o->setProperty ("on", over);
                emit ("kick:over", juce::var (o));
            }
        }

        bool audioDropped (const AudioPiece& piece, juce::Point<int>, juce::String& error) override
        {
            selectLast = plugin.addSampleLayer (piece, error);
            return selectLast;
        }

        void resized() override
        {
           #if JUCE_WEB_BROWSER
            if (browser != nullptr)
                browser->setBounds (getLocalBounds());
           #endif

            message.setBounds (getLocalBounds().reduced (60));
        }

    private:
        Kickopotamus& plugin;
        te::Plugin::Ptr keep;
       #if JUCE_WEB_BROWSER
        std::unique_ptr<webpage::Browser> browser;
       #else
        std::unique_ptr<juce::Component> browser;
       #endif
        juce::Label message;
        juce::ComponentBoundsConstrainer constrainer;
        juce::String pageState;   // el bombo que tiene la página (lo último que mandó o que se le mandó)
        int sentTurn = 0;         // cuántos se le han mandado: la página contesta con el último que ha puesto
        uint32_t lastHit = 0;
        double lastTempo = 0;
        bool lastFollow = false;
        bool ready = false;
        bool showingDrop = false, selectLast = false;   // selectLast: enseñar la capa recién añadida

        /** Audio que llega de la página, a trozos. */
        struct Upload { double sampleRate = 0; bool stereo = false; juce::int64 size = 0; juce::MemoryOutputStream data; };
        std::map<juce::String, std::unique_ptr<Upload>> uploads;

        void receiveData (const juce::String& id, const juce::String& base64)
        {
            const auto it = uploads.find (id);

            if (it == uploads.end() || ! juce::Base64::convertFromBase64 (it->second->data, base64)
                 || (juce::int64) it->second->data.getDataSize() < it->second->size)
                return;

            const auto u = std::move (it->second);
            uploads.erase (it);
            const auto total = u->data.getDataSize() / sizeof (float), n = u->stereo ? total / 2 : total;
            const auto* x = static_cast<const float*> (u->data.getData());
            std::vector<float> left (x, x + n), right;
            if (u->stereo) right.assign (x + n, x + 2 * n);

            if (! SampleStore::get().add (id, std::move (left), std::move (right), u->sampleRate))
                juce::Logger::writeToLog (plugin.getName() + txt (": la muestra no se ha podido guardar"));
        }

       #if JUCE_WEB_BROWSER
        /** Frecuencia, tono y pico (double), duración y canales (uint32) y el audio en float32, un canal detrás de otro. */
        std::optional<webpage::Resource> sample (const juce::String& id) const
        {
            const auto s = SampleStore::get().load (id, plugin.getSamplesFolder());

            if (s == nullptr)
                return std::nullopt;

            juce::MemoryOutputStream out;
            out.writeDouble (s->sr);
            out.writeDouble (s->f0);
            out.writeDouble (s->peak);
            out.writeInt ((int) s->L.size());
            out.writeInt (s->R.empty() ? 1 : 2);
            out.write (s->L.data(), s->L.size() * sizeof (float));
            out.write (s->R.data(), s->R.size() * sizeof (float));
            return webpage::resource (out.getData(), out.getDataSize(), "application/octet-stream");
        }
       #endif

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

            // Cada golpe (nota MIDI o escucha): el hipopótamo golpea y el cursor recorre el bombo
            const auto h = plugin.getLastHit();

            if (h.count != lastHit)
            {
                lastHit = h.count;
                auto* o = new juce::DynamicObject();
                o->setProperty ("vel", h.velocity);
                o->setProperty ("tr", h.tr);
                o->setProperty ("dur", h.seconds);
                emit ("kick:hit", juce::var (o));
            }

            // Tempo del proyecto
            if (const double bpm = plugin.getBpm(); bpm > 0 && std::abs (bpm - lastTempo) > 1.0e-6)
            {
                lastTempo = bpm;
                auto* o = new juce::DynamicObject();
                o->setProperty ("bpm", bpm);
                emit ("kick:tempo", juce::var (o));
            }

            // TECLADO cambiado en el dispositivo
            if (plugin.followsNotes() != lastFollow)
            {
                lastFollow = plugin.followsNotes();
                auto* o = new juce::DynamicObject();
                o->setProperty ("on", lastFollow);
                emit ("kick:keys", juce::var (o));
            }

            // El bombo ha cambiado fuera de la ventana (preset en el dispositivo, deshacer...)
            const auto json = plugin.getKickJson();

            if (json != pageState)
            {
                pageState = json;
                auto* o = new juce::DynamicObject();
                o->setProperty ("json", webpage::asciiJson (json));
                o->setProperty ("preset", plugin.getPresetIndex());
                o->setProperty ("sel", std::exchange (selectLast, false));
                o->setProperty ("n", ++sentTurn);
                emit ("kick:setK", juce::var (o));
            }
        }

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KickEditor)
    };
}

std::unique_ptr<te::Plugin::EditorComponent> Kickopotamus::createEditor()
{
    return std::make_unique<KickEditor> (*this);
}
}
