#pragma once

#include "Common.h"

/*
    Lo que comparten las ventanas hechas con una página web (Kickopotamus y Grillo): la página del original, tal
    cual, con un script añadido al final que la conecta con Valley. Va dentro del programa y se sirve desde
    dentro, sin internet. En Windows usa WebView2 (el motor de Edge); en Linux, WebKitGTK.
*/
namespace valley::webpage
{
    /** La página con otro script antes de </body>. */
    inline juce::String withScript (const char* html, int htmlSize, const char* script, int scriptSize)
    {
        const auto page = juce::String::fromUTF8 (html, htmlSize);
        const auto extra = "<script id=\"valley\">\n" + juce::String::fromUTF8 (script, scriptSize) + "\n</script>\n";
        const int at = page.lastIndexOf ("</body>");
        return at >= 0 ? page.substring (0, at) + extra + page.substring (at) : page + extra;
    }

    /** El mismo JSON con los acentos como \u00da: así pasa entero por cualquier puente (WebKitGTK lee Latin-1). */
    inline juce::String asciiJson (const juce::String& s)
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

    /** Lo que mide una ventana nueva: su tamaño ideal o, en pantallas pequeñas (o con mucho zoom de Windows), lo que quepa. */
    inline juce::Point<int> sizeOnScreen (juce::Point<int> ideal, juce::Point<int> smallest, juce::Point<int> margin)
    {
        auto area = juce::Rectangle<int> (1600, 1000);

        if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
            area = d->userArea;

        return { juce::jlimit (smallest.x, ideal.x, area.getWidth() - margin.x), juce::jlimit (smallest.y, ideal.y, area.getHeight() - margin.y) };
    }

    /** Lo que se enseña si no hay motor web. */
    inline juce::String missingEngineText (const juce::String& what, const juce::String& whatStillWorks)
    {
        return txt ("No se puede abrir la interfaz de ") + what + txt (" en este ordenador: falta el componente "
                    "Microsoft Edge WebView2 Runtime (viene con Windows 10 y 11 actualizados; también se "
                    "puede instalar gratis desde la web de Microsoft).\n\n") + whatStillWorks;
    }

   #if JUCE_WEB_BROWSER
    using Resource = juce::WebBrowserComponent::Resource;

    /** Con su propia carpeta de datos: ahí se quedan los ajustes que guarde la página. */
    inline juce::WebBrowserComponent::Options options (const juce::String& folder, juce::Colour background)
    {
        using Options = juce::WebBrowserComponent::Options;
        const auto data = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile (appFolderName()).getChildFile (folder);

        return Options{}
           #if JUCE_WINDOWS
            .withBackend (Options::Backend::webview2)   // Edge; el de por defecto en Windows sería el viejo Internet Explorer
           #endif
            .withWinWebView2Options (Options::WinWebView2{}.withUserDataFolder (data).withBackgroundColour (background).withStatusBarDisabled())
            .withNativeIntegrationEnabled()
            .withKeepPageLoadedWhenBrowserIsHidden();
    }

    inline Resource resource (const void* data, size_t size, const juce::String& type)
    {
        Resource r;
        r.data.resize (size);
        if (size > 0) std::memcpy (r.data.data(), data, size);
        r.mimeType = type;
        return r;
    }

    inline Resource text (const juce::String& s, const juce::String& type)
    {
        return resource (s.toRawUTF8(), s.getNumBytesAsUTF8(), type + "; charset=utf-8");
    }

    /** Con la marca BOM delante: si no, WebKit lee la página como Latin-1 (se lo salta el <meta charset>) y una
        expresión regular con acentos deja la página sin arrancar. */
    inline Resource html (const juce::String& page)     { return text (juce::String::charToString ((juce::juce_wchar) 0xfeff) + page, "text/html"); }

    /** El navegador, con un aviso en el registro si la página no carga. */
    struct Browser  : public juce::WebBrowserComponent
    {
        Browser (const Options& o, const juce::String& n)  : juce::WebBrowserComponent (o), name (n) {}

        bool pageLoadHadNetworkError (const juce::String& error) override
        {
            juce::Logger::writeToLog (name + txt (": la página no carga: ") + error);
            return true;
        }

        const juce::String name;
    };
   #endif
}
