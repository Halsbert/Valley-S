#pragma once

#include <JuceHeader.h>

namespace te = tracktion;

namespace valley
{
    /** Convierte texto UTF-8 (con acentos y ñ) en juce::String. */
    inline juce::String txt (const char* utf8)    { return juce::String::fromUTF8 (utf8); }

    /** Como printf, con el formato en UTF-8 (juce::String::formatted lo leería como Latin-1 y estropearía los acentos). */
    template <typename... Args>
    juce::String fmt (const char* utf8Format, Args... args)
    {
        char buffer[1024];
        std::snprintf (buffer, sizeof (buffer), utf8Format, args...);
        return juce::String::fromUTF8 (buffer);
    }

    /** Paleta de Valley S: carbón, texto claro y verde Pulso. */
    namespace Colours
    {
        const juce::Colour background   { 0xff121417 };   // fondo del timeline y huecos
        const juce::Colour panel        { 0xff1b1c21 };   // paneles
        const juce::Colour panelLight   { 0xff26292f };   // controles
        const juce::Colour panelHi      { 0xff30363d };   // seleccionado / encima
        const juce::Colour chrome       { 0xff101114 };   // barra de menús y de estado
        const juce::Colour line         { 0xff30343b };   // líneas finas
        const juce::Colour outline      { 0xff4b535d };   // bordes de controles
        const juce::Colour text         { 0xfff2f4f3 };
        const juce::Colour textDim      { 0xffbec6cc };
        const juce::Colour textFaint    { 0xff9aa5ae };
        const juce::Colour accent       { 0xff00f5a0 };   // activo, selección
        const juce::Colour accentAlt    { 0xff48dca8 };   // acento secundario
        const juce::Colour play         { 0xff00f5a0 };
        const juce::Colour record       { 0xffff6371 };
        const juce::Colour solo         { 0xffffc065 };
        const juce::Colour monitor      { 0xff76baff };
        const juce::Colour gridBar      { 0xff3d454e };
        const juce::Colour gridBeat     { 0xff282d33 };
        const juce::Colour meterDark    { 0xff163830 };

        const juce::Colour turquoise    { 0xff36b9b2 };

        /** Colores de pista: pizarra, musgo, arcilla, ámbar, cielo y roca. */
        inline juce::Colour forTrack (int index)
        {
            static const juce::Colour c[] = { juce::Colour (0xff6b8fb3), juce::Colour (0xff7fa36a), juce::Colour (0xffc9805b),
                                              juce::Colour (0xffd9a441), juce::Colour (0xff5aa9c9), juce::Colour (0xff9a88c4) };
            return c[(size_t) juce::jmax (0, index) % 6];
        }
    }

    /** Tipos de letra: Inter para la interfaz y JetBrains Mono para números (tiempo, BPM, dB). */
    namespace Fonts
    {
        inline juce::FontOptions ui (float size, bool bold = false)
        {
            return juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain);
        }

        inline juce::FontOptions mono (float size)
        {
            return juce::FontOptions ("JetBrains Mono", size, juce::Font::plain);
        }
    }

    /** Carpeta de datos de Valley S. (ajustes, autoguardado, temporales y proyectos). Con la variable de entorno
        VALLEY_PERFIL=pruebas se usa «Valley S pruebas»: las pruebas pueden ir a la vez que una sesión abierta
        sin tocar sus ajustes, su autoguardado ni sus archivos temporales. */
    inline juce::String appFolderName()
    {
        static const auto profile = juce::File::createLegalFileName (juce::SystemStats::getEnvironmentVariable ("VALLEY_PERFIL", {})).trim();
        return profile.isEmpty() ? juce::String ("Valley S") : "Valley S " + profile;
    }

    /** Extensión de los proyectos de Valley S. */
    inline const char* projectExtension = ".valleys";
}
