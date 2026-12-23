/*
    Ventana de Kickopotamus: la interfaz de Bombo (Bombo.html, tal cual) dentro de Valley S. La de Suricaja es la misma
    con su página (Suricaja.html) y su puente (Resources/Caja/CajaBridge.js).

    La página va en el programa y se sirve desde dentro (sin internet). Al final se le añade
    Resources/Kick/KickBridge.js, que la conecta con Valley: el bombo que se edita va al instrumento de la
    pista, el sonido sale por Valley (por la pista y sus efectos) y cada nota MIDI anima al hipopótamo.
    En Windows usa WebView2 (el motor de Edge); en Linux, WebKitGTK.
*/
#include "Engine/Kick/Kickopotamus.h"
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
        static const auto bombo = webpage::withScript (BinaryData::Bombo_html, BinaryData::Bombo_htmlSize, BinaryData::KickBridge_js, BinaryData::KickBridge_jsSize);
        static const auto suricaja = webpage::withScript (BinaryData::Suricaja_html, BinaryData::Suricaja_htmlSize, BinaryData::CajaBridge_js, BinaryData::CajaBridge_jsSize);
        return caja ? suricaja : bombo;
    }

    //==============================================================================
    class KickEditor  : public te::Plugin::EditorComponent,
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
                    .withResourceProvider ([caja] (const juce::String& path) -> std::optional<juce::WebBrowserComponent::Resource>
                    {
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
        uint32_t lastHit = 0;
        double lastTempo = 0;
        bool lastFollow = false;
        bool ready = false;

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
