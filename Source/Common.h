#pragma once

#include <JuceHeader.h>

namespace te = tracktion;

namespace valley
{
    /** Convierte texto UTF-8 (con acentos y ñ) en juce::String. */
    inline juce::String txt (const char* utf8)    { return juce::String::fromUTF8 (utf8); }

    /** Colores de la interfaz (tema oscuro neutro). */
    namespace Colours
    {
        const juce::Colour background   { 0xff1b1d21 };
        const juce::Colour panel        { 0xff24272c };
        const juce::Colour panelLight   { 0xff2e3238 };
        const juce::Colour outline      { 0xff3a3f46 };
        const juce::Colour text         { 0xffe4e6ea };
        const juce::Colour textDim      { 0xff8d939c };
        const juce::Colour accent       { 0xfff2a33a };   // ámbar
        const juce::Colour accentAlt    { 0xff4fb3c9 };   // turquesa
        const juce::Colour play         { 0xff5cc46a };
        const juce::Colour record       { 0xffe0504a };
        const juce::Colour gridBar      { 0xff3c4149 };
        const juce::Colour gridBeat     { 0xff2b2f35 };
    }

    /** Extensión de los proyectos de Valley S. */
    inline const char* projectExtension = ".valleys";
}
