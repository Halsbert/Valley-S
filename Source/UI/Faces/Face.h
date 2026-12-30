#pragma once

#include "Engine/AudioEngine.h"
#include "Engine/Effects/Effects.h"
#include "UI/Widgets.h"
#include "Pixels.h"

/** Las caras de los efectos: cada una con su propio dibujo, letra y mandos. Aquí está lo que comparten:
    cómo un control mueve su parámetro (deshacer, automatización al tocar, último tocado) y la señal en vivo. */
namespace valley::faces
{
    /** Una letra de Windows y su grosor («Light», «Black»…); si no está (Mac), la de Valley. */
    juce::Font face (const juce::String& family, const juce::String& style, float size);
    /** Lo mismo, con el tamaño como lo mide un programa de diseño (el de la letra, sin el hueco de la línea). */
    juce::Font sized (const juce::String& family, const juce::String& style, float points);
    /** Un texto con su línea de base en ese punto. */
    void write (juce::Graphics&, const juce::String&, juce::Point<float> base, const juce::Font&, juce::Colour, juce::Justification = juce::Justification::left);

    /** Los cambios de un parámetro, como un gesto que se puede deshacer y grabar. */
    struct Link
    {
        Link (AudioEngine& a, fx::Effect& e, int i)  : audio (a), keep (&e), effect (&e), index (i), param (&e.getParam (i)) {}

        const fx::ParamSpec& spec() const       { return effect->getSpecs()[(size_t) index]; }
        float value() const                     { return param->getCurrentValue(); }
        float normalised() const                { return param->getCurrentNormalisedValue(); }
        int choice() const                      { return juce::roundToInt (value()); }
        /** El valor como se escribe en español: con coma y con el signo menos de verdad. */
    juce::String text() const               { return param->getCurrentValueAsStringWithLabel().replaceCharacter ('-', (juce::juce_wchar) 0x2212); }
        /** Dos parámetros a la vez (un dibujo que se arrastra): el segundo, dentro del mismo paso de deshacer. */
        void begin (bool newStep = true);
        void move (float realValue)             { param->setParameter (realValue, juce::sendNotificationSync); }
        void moveNormalised (float v)           { param->setNormalisedParameter (v, juce::sendNotificationSync); }
        void end();
        void set (float realValue)              { begin(); move (realValue); end(); }
        void reset();

        AudioEngine& audio;
        te::Plugin::Ptr keep;
        fx::Effect* effect;
        int index;
        te::AutomatableParameter::Ptr param;

    private:
        float before = 0.0f;
        /** Mientras dura el gesto. Tracktion abre un paso de deshacer nuevo a los 350 ms de quietud: con la rueda o las flechas, el gesto quedaba partido
            y al deshacer sonaba lo de antes pero se guardaba lo de después. */
        std::shared_ptr<te::Edit::UndoTransactionInhibitor> together;
    };

    /** Un mando: se arrastra en cualquier punto de su zona y lo dibuja la cara (nombre y valor incluidos). */
    class Dial  : public ValleySlider
    {
    public:
        Dial (AudioEngine&, fx::Effect&, int index, const juce::String& name);
        void paint (juce::Graphics& g) override     { if (draw) draw (g, *this); }
        void mouseEnter (const juce::MouseEvent& e) override    { ValleySlider::mouseEnter (e); repaint(); }
        void mouseExit (const juce::MouseEvent& e) override     { ValleySlider::mouseExit (e); repaint(); }
        /** Si el parámetro cambia desde fuera (automatización, deshacer), se refleja. */
        bool sync();
        bool isHot() const      { return isMouseOverOrDragging(); }

        Link link;
        std::function<void (juce::Graphics&, Dial&)> draw;
        /** Cómo se escribe el valor, si no basta con el texto del parámetro. */
        std::function<juce::String (float)> words;
        juce::String amount() const     { return words ? words (link.value()) : link.text(); }
    };

    /** Elegir una opción con un clic: la cara dice dónde está cada una y la dibuja. */
    class Picker  : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        Picker (AudioEngine&, fx::Effect&, int index, const juce::String& name);
        int numChoices() const  { return link.spec().unit == fx::Unit::toggle ? 2 : link.spec().choices.size(); }
        void paint (juce::Graphics& g) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseExit (const juce::MouseEvent&) override      { hover = -1; repaint(); }
        bool sync();

        Link link;
        int hover = -1;
        std::function<juce::Rectangle<float> (int)> cell;
        std::function<void (juce::Graphics&, int choice, juce::Rectangle<float>, bool chosen, bool over)> draw;

    private:
        int last = -1;
        int at (juce::Point<float>) const;
    };

    /** Un mando realista: la pieza, una marca que gira y un arco fino con el valor. */
    void drawKnob (juce::Graphics&, px::Sprite&, juce::Point<float> centre, float size, float value, juce::Colour mark, juce::Colour track, juce::Colour amount,
                   float from = 0.0f, float inner = 0.48f, float outer = 0.80f);

    /** Un mando entero, con su valor y su nombre debajo. */
    struct KnobStyle
    {
        px::Sprite& piece;
        std::function<juce::Font (float size, bool bold)> words;
        juce::Colour ink, mark, track, amount;
        float most = 42.0f, from = 0.0f;
        bool tight = false;     // letra y huecos algo menores, para tres filas
    };
    void paintKnob (juce::Graphics&, Dial&, const KnobStyle&);

    /** Un piloto redondo. */
    void drawLamp (juce::Graphics&, juce::Point<float> centre, float radius, bool on, juce::Colour bright, juce::Colour deep);

    /** Una zona del dibujo que se arrastra: un parámetro a los lados y otro arriba y abajo (o solo uno). */
    class DragArea  : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        /** Lo que se mueve el parámetro (de 0 a 1) por cada punto, hacia la derecha o hacia arriba. */
        struct Axis { int index = -1; float perPoint = 0.0f; float octaves = 0.0f; };    // con octaves, el recorrido es en octavas (frecuencias)
        DragArea (AudioEngine& a, fx::Effect& e, const juce::String& name, const juce::String& tip);
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        /** Qué se mueve al coger ahí: primero a los lados, luego arriba y abajo. */
        std::function<std::pair<Axis, Axis> (juce::Point<float>)> axes;

    private:
        struct Held { std::unique_ptr<Link> link; float perPoint = 0.0f, start = 0.0f, octaves = 0.0f; };
        AudioEngine& audio;
        fx::Effect& effect;
        Held across, upward;
    };

    /** La señal que ha pasado por el efecto, a 25 lecturas por segundo. */
    struct Signal
    {
        static constexpr int size = 256;
        /** Da true si hay una lectura nueva (el efecto está sonando). */
        bool read (const fx::Effect&);
        /** Hace n lecturas. */
        float in (int n) const          { return input[(size_t) ((cursor - n + 2 * size) % size)]; }
        float second (int n) const      { return secondary[(size_t) ((cursor - n + 2 * size) % size)]; }

        bool live = false;

    private:
        std::array<float, size> input {}, secondary {};
        int cursor = 0;
        unsigned frame = 0;
        juce::uint32 last = 0;
    };

    class Face  : public juce::Component
    {
    public:
        Face (AudioEngine& a, fx::Effect& e)  : audio (a), effect (e), keep (&e) {}

        /** Lo que ocupa la cabecera. La cara pinta también por detrás; el nombre y los botones los pone la caja. */
        static constexpr int headerHeight = 30;
        /** La letra y la tinta del nombre, y el color de la caja plegada. */
        struct Header { juce::Colour back, ink; juce::Font title; };
        virtual Header header() const = 0;
        virtual int idealWidth (bool compact) const = 0;
        bool hitTest (int, int y) override      { return y >= headerHeight; }   // la cabecera es de la caja
        void paint (juce::Graphics&) final;
        /** 25 veces por segundo. «moving» es el botón Movimiento. */
        void tick (bool moving);
        /** Los parámetros que se pueden mover en la cara (para las pruebas). */
        std::set<int> covered() const   { return shown; }

    protected:
        virtual void animate (bool newReading, bool changed) = 0;
        /** Lo que no se mueve (materiales, luz, paisaje), en píxeles de la pantalla: se calcula al cambiar de tamaño. */
        virtual void renderBackground (int width, int height, float scale) = 0;
        virtual void draw (juce::Graphics&) = 0;
        Dial& dial (int index, const juce::String& name, std::function<void (juce::Graphics&, Dial&)>);
        Picker& picker (int index, const juce::String& name);
        /** Lo que suena ahora: dentro de ORIGIN, con lo que le suma su matriz. */
        float v (int i) const           { return effect.getMoved (i); }
        float n (int i) const           { return effect.getMovedNormalised (i); }

        AudioEngine& audio;
        fx::Effect& effect;
        te::Plugin::Ptr keep;
        juce::OwnedArray<Dial> dials;
        juce::OwnedArray<Picker> pickers;
        std::set<int> shown;
        Signal signal;
        bool animated = true;

    private:
        std::vector<float> previous;
        juce::Rectangle<int> rendered, wanted;
        float renderedScale = 0.0f, wantedScale = 1.0f;
    };

    std::unique_ptr<Face> createTopobajo (AudioEngine&, fx::Effect&);
    std::unique_ptr<Face> createSaturator (AudioEngine&, fx::Effect&);
    std::unique_ptr<Face> createHorizon (AudioEngine&, fx::Effect&);
    std::unique_ptr<Face> createCompressor (AudioEngine&, fx::Effect&);
    std::unique_ptr<Face> createGlue (AudioEngine&, fx::Effect&);
    std::unique_ptr<Face> createGate (AudioEngine&, fx::Effect&);
    std::unique_ptr<Face> createLimiter (AudioEngine&, fx::Effect&);
    std::unique_ptr<Face> createTransient (AudioEngine&, fx::Effect&);
    std::unique_ptr<Face> createAutoFilter (AudioEngine&, fx::Effect&);
    std::unique_ptr<Face> createAutoPan (AudioEngine&, fx::Effect&);
    std::unique_ptr<Face> createChorus (AudioEngine&, fx::Effect&);
    std::unique_ptr<Face> createPhaser (AudioEngine&, fx::Effect&);
    std::unique_ptr<Face> createFlux (AudioEngine&, fx::Effect&);
    std::unique_ptr<Face> createOverdrive (AudioEngine&, fx::Effect&);
    std::unique_ptr<Face> createRedux (AudioEngine&, fx::Effect&);
    std::unique_ptr<Face> createMutation (AudioEngine&, fx::Effect&);
    std::unique_ptr<Face> createStrata (AudioEngine&, fx::Effect&);
    std::unique_ptr<Face> createDelay (AudioEngine&, fx::Effect&);
    std::unique_ptr<Face> createRift (AudioEngine&, fx::Effect&);
    std::unique_ptr<Face> createAbyss (AudioEngine&, fx::Effect&);
    std::unique_ptr<Face> createVortex (AudioEngine&, fx::Effect&);
    std::unique_ptr<Face> createSpectra (AudioEngine&, fx::Effect&);
    std::unique_ptr<Face> createMorph (AudioEngine&, fx::Effect&);
    std::unique_ptr<Face> createEq (AudioEngine&, fx::Effect&);
    std::unique_ptr<Face> createTuner (AudioEngine&, fx::Effect&);
    std::unique_ptr<Face> createUtility (AudioEngine&, fx::Effect&);
    std::unique_ptr<Face> createGranite (AudioEngine&, fx::Effect&);     // el instrumento

    /** La cara de ese efecto, o nada si todavía usa el panel general. */
    std::unique_ptr<Face> create (AudioEngine&, te::Plugin&);
}
