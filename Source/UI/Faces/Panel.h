#pragma once

#include "Face.h"

/** Lo que comparten las caras de panel liso: el material, las pantallas hundidas, el brillo del vidrio, las curvas que
    lucen y las opciones escritas. Cada efecto pone su color, su letra, sus mandos y lo que enseña su pantalla. */
namespace valley::faces
{
    /** La letra, las tintas y los mandos de una cara. */
    struct Look
    {
        const char* family;
        const char* regular;
        const char* bold;
        float title;
        juce::Colour ink, accent, glass, track, amount, mark;
        float most = 46.0f;
        juce::Font words (float size, bool heavy = false) const     { return sized (family, heavy ? bold : regular, size); }
        juce::Colour dim() const                                    { return ink.withMultipliedAlpha (0.66f); }
    };

    /** Panel mate: color, dónde cae la luz y cuánto, grano, relieve y cepillado. */
    struct Matt
    {
        float r, g, b;
        float lx = 200.0f, ly = -20.0f, top = 1.2f, fall = 0.6f, reach = 620.0f, grain = 3.0f, relief = 3.5f, head = 0.82f, brush = 0.0f;
        void paint (juce::Image&, float scale, juce::Rectangle<float>) const;
        bool pale() const   { return r + g + b > 330.0f; }
    };

    /** Una pantalla hundida en el panel, y el reflejo de su vidrio. */
    void sinkScreen (juce::Image&, float scale, juce::Rectangle<float>, juce::Colour, float corner = 7.0f);
    void sheen (juce::Graphics&, juce::Rectangle<float>, float corner = 7.0f, float strength = 0.05f);

    /** Una curva de n tramos: f (0 a 1) da el punto. */
    template <typename Fn>
    juce::Path curve (int n, Fn&& f)
    {
        juce::Path p;
        for (int i = 0; i <= n; ++i)
        {
            const juce::Point<float> at = f ((float) i / (float) n);
            if (i == 0) p.startNewSubPath (at); else p.lineTo (at);
        }
        return p;
    }
    void line (juce::Graphics&, const juce::Path&, juce::Colour, float width);
    void dashed (juce::Graphics&, const juce::Path&, juce::Colour, float width);
    /** Una línea encendida: el trazo y su halo. */
    void glow (juce::Graphics&, const juce::Path&, juce::Colour, float width, float spread = 5.0f);
    /** Lo que hay entre la curva y esa altura, con un degradado de arriba abajo. */
    void fillUnder (juce::Graphics&, juce::Path, float floorY, float topY, juce::Colour top, juce::Colour bottom);
    void dot (juce::Graphics&, juce::Point<float>, float radius, juce::Colour fill, juce::Colour edge = {}, float edgeWidth = 1.4f);

    juce::String hzText (float hz);
    inline float hzToX (float hz, float x, float w, float low = 20.0f, float high = 20000.0f)    { return x + std::log (hz / low) / std::log (high / low) * w; }
    inline float xToHz (float t, float low = 20.0f, float high = 20000.0f)                       { return low * std::pow (high / low, t); }
    /** Las formas del LFO de Auto Filter y Auto Pan (−1 a 1); la aleatoria, como ejemplo. */
    float lfoShape (int shape, float phase);

    /** Opciones escritas en fila, con la elegida subrayada. Devuelve lo que ocupan. */
    int writeOptions (Picker&, const Look&, juce::StringArray, float size, float gap);
    /** Un piloto con su nombre: enciende y apaga. */
    void lampSwitch (Picker&, const Look&, const juce::String&, juce::Colour bright, juce::Colour deep, float size = 13.0f);
    /** Las formas del LFO, como dibujos. */
    void shapeIcons (Picker&, const Look&, float spacing, float width);

    /** Las últimas muestras que han entrado y salido, ya alineadas (se descuenta la latencia del efecto). */
    struct Wave
    {
        std::vector<float> in, left, right;
        bool read (const fx::Effect&, int count);
        /** Dónde empieza una subida por cero en la primera mitad, para que la onda se vea quieta. */
        int start() const;
    };

    /** Una onda dentro de un rectángulo; con más muestras que píxeles, el máximo y el mínimo de cada columna. */
    juce::Path trace (const std::vector<float>&, int first, int count, juce::Rectangle<float>, float gain);

    /** La onda que entra y la que sale, quietas y a su tamaño: cada una se ajusta a su propio pico. */
    struct Scope
    {
        Wave wave;
        int first = 0, count = 1200;
        float inGain = 1.0f, outGain = 1.0f;
        void read (const fx::Effect&, int samples, bool steady = true);
        juce::Path input (juce::Rectangle<float> r) const       { return trace (wave.in, first, count, r, inGain); }
        juce::Path output (juce::Rectangle<float> r) const      { return trace (wave.left, first, count, r, outGain); }
    };

    /** El espectro de una señal, en dB, con caída suave. */
    class Spectrum
    {
    public:
        static constexpr int size = 4096;
        void feed (const float* samples, double sampleRate);
        void fall (float db);
        float at (float hz) const;
        bool silent() const     { return loudest < -100.0f; }

    private:
        juce::dsp::FFT fft { 12 };
        std::vector<float> work = std::vector<float> ((size_t) size * 2), level = std::vector<float> ((size_t) size / 2, -120.0f);
        double rate = 48000.0;
        float loudest = -120.0f;
    };

    class PanelFace  : public Face
    {
    public:
        struct Widths { int normal, compact; };
        PanelFace (AudioEngine&, fx::Effect&, Look, Matt, const char* knob, int knobSize, Widths, const juce::String& sceneTip);
        ~PanelFace() override;

        Header header() const override;
        int idealWidth (bool compact) const override        { return compact ? widths.compact : widths.normal; }
        void resized() override;

    protected:
        /** Coloca las pantallas y los mandos. */
        virtual void arrange() = 0;
        /** Dónde se arrastra. */
        virtual juce::Rectangle<float> sceneArea() const    { return screens[0]; }
        /** Rehace el fondo al cambiar las pantallas. */
        void rebuild();
        /** Lo que no se mueve: rejillas y letreros. */
        virtual void still (juce::Graphics&) {}
        /** El material, si no es liso. */
        virtual void material (juce::Image& i, float s)     { matt.paint (i, s, getLocalBounds().toFloat()); }
        /** Lo que se mueve, en cada lectura. Va recortado a las pantallas si clip es true. */
        virtual void live (juce::Graphics&) = 0;
        /** Lee la señal; da true si hay que volver a dibujar aunque no suene nada (algo que aún cae). */
        virtual bool listen (bool /*on*/)                   { return false; }

        Dial& knob (int index, const juce::String& name, float from = 0.0f);
        /** Una fila de mandos repartidos por igual. */
        static void row (juce::Rectangle<int>, std::initializer_list<juce::Component*>);
        /** Pantalla arriba y una fila de mandos debajo: devuelve la fila. */
        juce::Rectangle<int> screenOverRow (float side = 20.0f);
        bool sounding() const       { return signal.live && animated; }

        void animate (bool, bool changed) override;
        void renderBackground (int width, int height, float scale) override;
        void draw (juce::Graphics&) override;

        Look look;
        Matt matt;
        px::Sprite piece;
        Widths widths;
        DragArea scene;
        std::vector<juce::Rectangle<float>> screens;
        float corner = 7.0f, shine = 0.05f, scale = 1.0f;
        bool clip = true;       // lo que se mueve, solo dentro de las pantallas
        bool sunk = true;       // con pantalla de vidrio (si no, el dibujo va sobre el panel)
        bool tight = false;

    private:
        juce::Image base;
        bool wasMoving = false;
    };
}
