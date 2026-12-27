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

    /** Un píxel que se va pintando, con su transparencia (sirve igual para un fondo que para una pieza suelta). */
    struct Layer
    {
        float r = 0, g = 0, b = 0, a = 0;       // ya multiplicados por a, de 0 a 255 (a, de 0 a 1)
        void over (float R, float G, float B, float e)      { r += (R - r) * e; g += (G - g) * e; b += (B - b) * e; a += (1.0f - a) * e; }
        void over (float v, float e)                        { over (v, v, v, e); }
        void dark (float e)                                 { over (0.0f, 0.0f, 0.0f, e); }
    };

    inline juce::uint8 byte (float v)       { return (juce::uint8) juce::jlimit (0, 255, juce::roundToInt (v)); }

    /** Pinta una zona píxel a píxel: f (x, y en puntos, capa, x, y en píxeles). */
    template <typename Fn>
    void shade (juce::Image& image, float scale, juce::Rectangle<float> area, Fn&& f)
    {
        juce::Image::BitmapData d (image, juce::Image::BitmapData::readWrite);
        const int x0 = juce::jlimit (0, d.width, (int) std::floor (area.getX() * scale)), x1 = juce::jlimit (0, d.width, (int) std::ceil (area.getRight() * scale));
        const int y0 = juce::jlimit (0, d.height, (int) std::floor (area.getY() * scale)), y1 = juce::jlimit (0, d.height, (int) std::ceil (area.getBottom() * scale));

        for (int y = y0; y < y1; ++y)
        {
            auto* p = reinterpret_cast<juce::PixelARGB*> (d.getPixelPointer (x0, y));
            for (int x = x0; x < x1; ++x, ++p)
            {
                Layer c { (float) p->getRed(), (float) p->getGreen(), (float) p->getBlue(), (float) p->getAlpha() / 255.0f };
                f (((float) x + 0.5f) / scale, ((float) y + 0.5f) / scale, c, x, y);
                const auto alpha = byte (c.a * 255.0f);
                p->setARGB (alpha, juce::jmin (alpha, byte (c.r)), juce::jmin (alpha, byte (c.g)), juce::jmin (alpha, byte (c.b)));
            }
        }
    }

    /** Un trozo del dibujo ya calculado, con transparencia: se coloca donde haga falta. */
    struct Patch
    {
        juce::Image image;
        juce::Rectangle<float> area;

        /** f (x, y en puntos de la cara, capa, x, y en píxeles de la pieza). */
        template <typename Fn>
        static Patch make (juce::Rectangle<float> r, float scale, Fn&& f)
        {
            const float x = std::floor (r.getX() * scale) / scale, y = std::floor (r.getY() * scale) / scale;
            const int w = juce::jmax (1, (int) std::ceil ((r.getRight() - x) * scale)), h = juce::jmax (1, (int) std::ceil ((r.getBottom() - y) * scale));
            Patch p { blank (w, h), { x, y, (float) w / scale, (float) h / scale } };
            shade (p.image, scale, { (float) w / scale, (float) h / scale }, [&] (float X, float Y, Layer& c, int i, int j) { f (x + X, y + Y, c, i, j); });
            return p;
        }

        void draw (juce::Graphics& g, juce::Point<float> move = {}) const
        {
            g.setOpacity (1.0f);
            g.drawImage (image, area + move);
        }
    };

    /** De luz a pantalla (0 a 255), con la respuesta de una película: la misma que en Tests/Faces. */
    float film (float light);
    /** Lo que refleja un metal visto de frente, según hacia dónde mira. Es el estudio de Tests/Faces; soft lo emborrona. */
    float mirror (float nx, float ny, float nz, float soft);
    /** Distancia al borde de un rectángulo redondeado (negativa, dentro). */
    float toEdge (float x, float y, juce::Rectangle<float>, float corner);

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
