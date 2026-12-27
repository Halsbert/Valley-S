#pragma once

#include "Common.h"

/** Dibujar píxel a píxel (materiales, luz, agua) para las caras realistas de los efectos. */
namespace valley::faces::px
{
    inline float clamp (float x, float a = 0.0f, float b = 1.0f)    { return juce::jlimit (a, b, x); }
    inline float mix (float a, float b, float t)                    { return a + (b - a) * t; }
    inline float smooth (float a, float b, float x)                 { x = clamp ((x - a) / (b - a)); return x * x * (3.0f - 2.0f * x); }

    inline float hash (int x, int y)
    {
        auto h = (juce::uint32) x * 374761393u + (juce::uint32) y * 668265263u;
        h = (h ^ (h >> 13)) * 1274126177u;
        return (float) ((h ^ (h >> 16)) & 0xffffffu) / 16777216.0f;
    }

    inline float noise (float x, float y)
    {
        const int i = (int) std::floor (x), j = (int) std::floor (y);
        float a = x - (float) i, b = y - (float) j;
        a = a * a * (3.0f - 2.0f * a);
        b = b * b * (3.0f - 2.0f * b);
        return mix (mix (hash (i, j), hash (i + 1, j), a), mix (hash (i, j + 1), hash (i + 1, j + 1), a), b);
    }

    inline float fbm (float x, float y, int octaves)
    {
        float v = 0.0f, a = 0.5f;
        while (octaves-- > 0) { v += a * noise (x, y); x = x * 2.03f + 7.3f; y = y * 2.03f + 3.1f; a *= 0.5f; }
        return v;
    }

    /** Un color con luz de verdad (sin techo en 1), para mezclar antes de pasarlo a la pantalla. */
    struct Light
    {
        float r = 0, g = 0, b = 0;
        Light operator+ (Light o) const     { return { r + o.r, g + o.g, b + o.b }; }
        Light operator* (float s) const     { return { r * s, g * s, b * s }; }
    };
    inline Light mix (Light a, Light b, float t)    { return a * (1.0f - t) + b * t; }

    inline juce::Image blank (int w, int h)
    {
        return juce::Image (juce::Image::ARGB, juce::jmax (1, w), juce::jmax (1, h), true, juce::SoftwareImageType());
    }

    inline juce::uint8 byte (float v)       { return (juce::uint8) juce::jlimit (0, 255, juce::roundToInt (v)); }

    /** Una pieza de Resources/Faces. */
    juce::Image piece (const char* data, int size);
    /** Reducida con la media de los píxeles que caen en cada uno (JUCE los salta, y se vería con dientes). */
    juce::Image reduced (const juce::Image&, int w, int h);

    /** Una pieza a los tamaños que se van pidiendo: cada uno se calcula una vez. */
    class Sprite
    {
    public:
        Sprite (const char* data, int size)  : original (piece (data, size)) {}
        /** La dibuja en esa zona, a la resolución de la pantalla. */
        void draw (juce::Graphics&, juce::Rectangle<float>);
        float aspect() const    { return (float) original.getHeight() / (float) original.getWidth(); }
        const juce::Image& full() const     { return original; }

    private:
        juce::Image original;
        std::map<std::pair<int, int>, juce::Image> sizes;
    };
}
