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

    /** Colores de la interfaz: Naturaleza digital (mineral, petróleo y turquesa). */
    namespace Colours
    {
        const juce::Colour background   { 0xfff0f0ec };   // fondo del timeline y huecos
        const juce::Colour panel        { 0xfffafaf7 };   // paneles
        const juce::Colour panelLight   { 0xffffffff };   // controles
        const juce::Colour panelHi      { 0xffe5e8e3 };   // seleccionado / encima
        const juce::Colour chrome       { 0xffedeee9 };   // barra de menús y de estado
        const juce::Colour line         { 0xffd2d6d1 };   // líneas finas
        const juce::Colour outline      { 0xffabb9b6 };   // bordes de controles
        const juce::Colour text         { 0xff26343d };
        const juce::Colour textDim      { 0xff465e69 };
        const juce::Colour textFaint    { 0xff526975 };
        const juce::Colour accent       { 0xff183d49 };   // petróleo: activo, selección
        const juce::Colour accentAlt    { 0xff006e70 };   // valle: reproducir, encendido
        const juce::Colour play         { 0xff00736a };
        const juce::Colour record       { 0xffbd3045 };
        const juce::Colour solo         { 0xff966000 };
        const juce::Colour monitor      { 0xff1766a0 };
        const juce::Colour gridBar      { 0xffa5bec9 };
        const juce::Colour gridBeat     { 0xffdce5e9 };
        const juce::Colour meterDark    { 0xff183d49 };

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
