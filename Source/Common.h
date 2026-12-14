#pragma once

#include <JuceHeader.h>

namespace te = tracktion;

namespace valley
{
    /** Convierte texto UTF-8 (con acentos y ñ) en juce::String. */
    inline juce::String txt (const char* utf8)    { return juce::String::fromUTF8 (utf8); }

    /** Colores de la interfaz: «Precisión» (gris pizarra, líneas de 1 px, ámbar para lo activo). */
    namespace Colours
    {
        const juce::Colour background   { 0xff0d0f12 };   // fondo del timeline y huecos
        const juce::Colour panel        { 0xff121519 };   // paneles
        const juce::Colour panelLight   { 0xff171b20 };   // controles
        const juce::Colour panelHi      { 0xff1e232a };   // seleccionado / encima
        const juce::Colour chrome       { 0xff0a0b0d };   // barra de menús y de estado
        const juce::Colour line         { 0xff22282f };   // líneas finas
        const juce::Colour outline      { 0xff2d343c };   // bordes de controles
        const juce::Colour text         { 0xffe6e9ed };
        const juce::Colour textDim      { 0xffa7b0ba };
        const juce::Colour textFaint    { 0xff737d88 };
        const juce::Colour accent       { 0xffff9d3d };   // última luz: activo, selección
        const juce::Colour accentAlt    { 0xff6fc3a8 };   // valle: reproducir, encendido
        const juce::Colour play         { 0xff6fc3a8 };
        const juce::Colour record       { 0xffef4b4f };
        const juce::Colour solo         { 0xffe9c54a };
        const juce::Colour monitor      { 0xff5aa9e6 };
        const juce::Colour gridBar      { 0xff2d343c };
        const juce::Colour gridBeat     { 0xff171b20 };
        const juce::Colour meterDark    { 0xff07080a };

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

    /** Extensión de los proyectos de Valley S. */
    inline const char* projectExtension = ".valleys";
}
