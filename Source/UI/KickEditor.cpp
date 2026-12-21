/*
    Ventana de Kickopotamus: la interfaz de Bombo (Bombo.html, tal cual) dentro de Valley S.

    La página va en el programa y se sirve desde dentro (sin internet). Al final se le añade
    Resources/Kick/KickBridge.js, que la conecta con Valley: el bombo que se edita va al instrumento de la
    pista, el sonido sale por Valley (por la pista y sus efectos) y cada nota MIDI anima al hipopótamo.
    En Windows usa WebView2 (el motor de Edge); en Linux, WebKitGTK.
*/
#include "Engine/Kick/Kickopotamus.h"
#include "UI/Hippo.h"
#include "BinaryData.h"

namespace valley::kick
{
namespace
{
    /** Bombo.html con el puente de Valley antes de </body>. */
    const juce::String& pageHtml()
    {
        static const juce::String html = []
        {
            auto bombo = juce::String::fromUTF8 (BinaryData::Bombo_html, BinaryData::Bombo_htmlSize);
            const auto bridge = juce::String::fromUTF8 (BinaryData::KickBridge_js, BinaryData::KickBridge_jsSize);
            const auto script = "<script id=\"valley\">\n" + bridge + "\n</script>\n";
            const int at = bombo.lastIndexOf ("</body>");
            return at >= 0 ? bombo.substring (0, at) + script + bombo.substring (at) : bombo + script;
        }();

        return html;
    }

    /** El mismo JSON con los acentos como \u00da: así pasa entero por cualquier puente (WebKitGTK lee Latin-1). */
    juce::String asciiJson (const juce::String& s)
    {
        juce::String out;
        out.preallocateBytes (s.getNumBytesAsUTF8() + 64);

        for (auto p = s.getCharPointer(); ! p.isEmpty();)
        {
            auto c = (uint32_t) p.getAndAdvance();

            auto unit = [&out] (uint32_t u)  { out << "\\u" << juce::String::toHexString ((int) u).paddedLeft ('0', 4); };

            if (c < 0x7f)            out << juce::String::charToString ((juce::juce_wchar) c);
            else if (c < 0x10000)    unit (c);
            else                     { c -= 0x10000; unit (0xd800 + (c >> 10)); unit (0xdc00 + (c & 0x3ff)); }
        }

        return out;
    }

   #if JUCE_WEB_BROWSER
    juce::WebBrowserComponent::Options browserOptions()
    {
        using Options = juce::WebBrowserComponent::Options;
        const auto data = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                            .getChildFile (appFolderName()).getChildFile ("Kickopotamus");

        return Options{}
           #if JUCE_WINDOWS
            .withBackend (Options::Backend::webview2)   // Edge; el de por defecto en Windows sería el viejo Internet Explorer
           #endif
            .withWinWebView2Options (Options::WinWebView2{}
                                        .withUserDataFolder (data)   // los presets propios y ajustes de Bombo se quedan aquí
                                        .withBackgroundColour (juce::Colour (0xff1b1f22))
                                        .withStatusBarDisabled())
            .withNativeIntegrationEnabled()
            .withKeepPageLoadedWhenBrowserIsHidden();
    }
   #endif

   #if JUCE_WEB_BROWSER
    /** El navegador, con un aviso en el registro si la página no carga. */
    struct KickBrowser  : public juce::WebBrowserComponent
    {
        using juce::WebBrowserComponent::WebBrowserComponent;

        bool pageLoadHadNetworkError (const juce::String& error) override
        {
            juce::Logger::writeToLog (txt ("Kickopotamus: la página no carga: ") + error);
            return true;
        }
    };
   #endif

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
            auto options = browserOptions();

            if (juce::WebBrowserComponent::areOptionsSupported (options))
            {
                pageState = plugin.getKickJson();

                options = options
                    .withResourceProvider ([] (const juce::String& path) -> std::optional<juce::WebBrowserComponent::Resource>
                    {
                        if (path != "/" && path != "/index.html")
                            return std::nullopt;

                        // Con la marca BOM delante: si no, WebKit lee la página como Latin-1 (se lo salta el <meta charset>)
                        // y una expresión regular con acentos deja a Bombo sin arrancar
                        const auto utf8 = pageHtml().toRawUTF8();
                        const auto size = std::strlen (utf8);
                        const unsigned char bom[] = { 0xef, 0xbb, 0xbf };
                        juce::WebBrowserComponent::Resource r;
                        r.data.resize (size + 3);
                        std::memcpy (r.data.data(), bom, 3);
                        std::memcpy (r.data.data() + 3, utf8, size);
                        r.mimeType = "text/html; charset=utf-8";
                        return r;
                    })
                    .withInitialisationData ("kick", asciiJson (pageState))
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
                    .withEventListener ("kick:hit", [this] (const juce::var& v)   { plugin.auditionHit ((int) v.getProperty ("tr", 0)); })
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
                        juce::Logger::writeToLog ("Kickopotamus: ventana de Bombo lista");
                    });

                browser = std::make_unique<KickBrowser> (options);
                addAndMakeVisible (*browser);
                browser->goToURL (juce::WebBrowserComponent::getResourceProviderRoot());
            }
           #endif

            if (browser == nullptr)
            {
                message.setText (txt ("No se puede abrir la interfaz de Kickopotamus en este ordenador: falta el componente "
                                      "Microsoft Edge WebView2 Runtime (viene con Windows 10 y 11 actualizados; también se "
                                      "puede instalar gratis desde la web de Microsoft).\n\nEl instrumento suena igual: los "
                                      "presets se pueden elegir en su dispositivo, abajo."),
                                 juce::dontSendNotification);
                message.setJustificationType (juce::Justification::centred);
                message.setColour (juce::Label::textColourId, juce::Colour (0xffebe6d6));
                addAndMakeVisible (message);
            }

            lastHit = plugin.getLastHit().count;
            lastTempo = plugin.getBpm();
            lastFollow = plugin.followsNotes();

            // 1280 × 820 si cabe; en pantallas pequeñas (o con mucho zoom de Windows), lo que quepa
            auto area = juce::Rectangle<int> (1600, 1000);

            if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
                area = d->userArea;

            setSize (juce::jlimit (900, 1280, area.getWidth() - 40), juce::jlimit (560, 820, area.getHeight() - 90));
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

        void paint (juce::Graphics& g) override   { g.fillAll (juce::Colour (0xff1b1f22)); }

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
        std::unique_ptr<KickBrowser> browser;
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
                o->setProperty ("json", asciiJson (json));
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
