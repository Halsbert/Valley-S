#pragma once

#include "Engine/AudioEngine.h"
#include "Engine/Chameleon/Chameleon.h"
#include "UI/AudioDrop.h"
#include "UI/Faces/Face.h"

/** Los mandos y las pantallas de la ventana de Chameleon: verde de hoja por la noche, y el color de la nota en lo que suena. */
namespace valley::chameleon::ui
{
    namespace tone
    {
        const juce::Colour back { 0xff121a17 }, panel { 0xff1b2723 }, deep { 0xff0c1210 }, line { 0xff31423b }, ink { 0xffeaf2e8 }, soft { 0xffa3b8ac }, leaf { 0xff9bd65b },
                           gold { 0xfff3c45a }, coral { 0xfff2795c }, sky { 0xff63c6dd };
    }
    juce::Font font (float size, bool bold = false);
    /** El color de una nota: da la vuelta entera en dos octavas y media, sin pasar por los apagados. */
    juce::Colour colourOf (int note);
    void panel (juce::Graphics&, juce::Rectangle<float>, float corner = 7.0f);
    void well (juce::Graphics&, juce::Rectangle<float>, float corner = 5.0f);

    /** Lo que comparten las piezas de una ventana. */
    struct Shared
    {
        Shared (AudioEngine& a, Chameleon& s)  : audio (a), synth (s), keep (&s) {}

        const Program& program() const              { return synth.getProgram(); }
        /** Cambia el programa. Mientras se arrastra, commit falso: se oye, pero no se apunta para deshacer hasta el final. */
        void edit (const std::function<void (Program&)>&, const juce::String& name, bool commit = true);
        /** Las zonas elegidas; en la vista rápida, la suya. */
        std::vector<int> chosen() const;
        void editZones (const std::function<void (Zone&)>&, const juce::String& name, bool commit = true);
        const Zone* zone() const;                   // la primera de las elegidas
        std::shared_ptr<const Sample> sample() const;
        void choose (int zone, bool more = false);
        void say (const juce::String& t) const      { if (onMessage) onMessage (t); }
        float value (int param) const               { return synth.getParam (param).getCurrentValue(); }

        AudioEngine& audio;
        Chameleon& synth;
        te::Plugin::Ptr keep;
        std::vector<int> selected { 0 };
        unsigned selection = 1;                     // sube al elegir otra zona
        std::function<void (const juce::String&)> onMessage;
    };

    void typeOver (juce::Component& over, juce::Rectangle<int> area, const juce::String& text, std::function<void (const juce::String&)> done);

    /** Una perilla de un parámetro. */
    class Knob  : public faces::Dial
    {
    public:
        Knob (Shared&, int index, const juce::String& name, float size = 34.0f, bool centred = false);
        void paint (juce::Graphics&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
    private:
        void typeValue();
        float size;
        bool centred;
    };

    /** Un parámetro como barra: las cantidades de la matriz. */
    class Bar  : public faces::Dial
    {
    public:
        Bar (Shared&, int index, const juce::String& name);
        void paint (juce::Graphics&) override;
    };

    /** Elegir de una lista: un parámetro o algo del programa. */
    class Choice  : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        Choice (const juce::String& name, std::function<juce::StringArray()> items, std::function<int()> get, std::function<void (int)> set);
        Choice (Shared&, int param, const juce::String& name);
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override {}
        void mouseEnter (const juce::MouseEvent&) override      { repaint(); }
        void mouseExit (const juce::MouseEvent&) override       { repaint(); }
        void sync();
        void open();
        bool named = true;                          // el nombre encima; si no, solo el valor
        std::function<juce::StringArray()> items;
        std::function<int()> get;
        std::function<void (int)> set;
    private:
        int last = -2;
        juce::String lastText;
    };

    /** Encender y apagar. */
    class Toggle  : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        Toggle (const juce::String& name, std::function<bool()> get, std::function<void (bool)> set);
        Toggle (Shared&, int param, const juce::String& name);
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent& e) override     { if (! e.mods.isPopupMenu()) { set (! get()); repaint(); } }
        void mouseEnter (const juce::MouseEvent&) override      { repaint(); }
        void mouseExit (const juce::MouseEvent&) override       { repaint(); }
        void sync()                                 { if (get() != last) { last = get(); repaint(); } }
        std::function<bool()> get;
        std::function<void (bool)> set;
        juce::Colour lit = tone::leaf;
    private:
        bool last = false;
    };

    /** Un botón. */
    class Push  : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        Push (const juce::String& name, std::function<void()> f)  : onClick (std::move (f))     { setName (name); setTitle (name); setMouseCursor (juce::MouseCursor::PointingHandCursor); }
        void paint (juce::Graphics&) override;
        void mouseUp (const juce::MouseEvent& e) override       { if (contains (e.getPosition()) && ! e.mods.isPopupMenu()) onClick(); repaint(); }
        void mouseDown (const juce::MouseEvent&) override       { repaint(); }
        void mouseEnter (const juce::MouseEvent&) override      { repaint(); }
        void mouseExit (const juce::MouseEvent&) override       { repaint(); }
        std::function<void()> onClick;
        std::function<bool()> lit;
    };

    /** Un número del programa: se arrastra, se escribe con doble clic y va con la rueda. */
    class Field  : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        Field (const juce::String& name, double low, double high, double perPoint, std::function<double()> get, std::function<void (double, bool)> set);
        std::function<juce::String (double)> words;
        std::function<double (const juce::String&, double)> parse;
        double plain = 0;                           // a lo que vuelve con Ctrl+clic
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
        void mouseEnter (const juce::MouseEvent&) override      { repaint(); }
        void mouseExit (const juce::MouseEvent&) override       { repaint(); }
        void sync()                                 { const auto t = text(); if (t != last) { last = t; repaint(); } }
        juce::String text() const                   { return words ? words (get()) : juce::String (juce::roundToInt (get())); }
        std::function<double()> get;
    private:
        double low, high, perPoint, from = 0, now = 0;
        std::function<void (double, bool)> set;
        juce::String last;
        bool held = false, moved = false;
    };

    //==============================================================================
    /** La onda de la zona elegida, con su principio, su final, su bucle y sus cortes. */
    class WaveView  : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        explicit WaveView (Shared&);
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
        void tick();
        void showAll()                              { from = 0; to = 1; repaint(); }

        enum Handle { nothing, start, end, loopStart, loopEnd, crossfade, slice0 };
        float xOf (double sample) const;            // para las pruebas también
        double sampleAt (float x) const;

    private:
        int handleAt (juce::Point<float>) const;
        void drag (double at, bool commit);
        void measure();
        juce::Rectangle<float> area() const         { return getLocalBounds().toFloat().reduced (1.0f).withTrimmedBottom (15.0f).withTrimmedTop (13.0f); }
        Shared& shared;
        double from = 0, to = 1;                    // lo que se ve, de 0 a 1
        std::weak_ptr<const Sample> measured;
        std::vector<std::pair<float, float>> blocks[2];
        int held = nothing, hover = nothing;
        double heldFrom = 0, heldTo = 0, grabbed = 0, offset = 0;
        unsigned revision = 0, selection = 0;
        bool sounding = false;
    };

    /** El teclado y las zonas: a los lados, las teclas; hacia arriba, la fuerza. */
    class KeyMap  : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        explicit KeyMap (Shared&);
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void tick();
        int keyAt (float x) const;
        juce::Rectangle<float> boundsOf (const Zone&) const;
        juce::Rectangle<float> grid() const         { return getLocalBounds().toFloat().reduced (1.0f).withTrimmedBottom (onlyKeys ? 0.0f : keysHeight); }
        bool onlyKeys = false;                      // en la vista rápida, solo las teclas
        int dropKey = -1;                           // donde va a caer lo que se arrastra
        static constexpr float keysHeight = 44.0f;

    private:
        juce::Rectangle<float> keys() const         { return onlyKeys ? getLocalBounds().toFloat().reduced (1.0f) : getLocalBounds().toFloat().reduced (1.0f).removeFromBottom (keysHeight); }
        void play (int key, float velocity);
        int zoneAt (juce::Point<float>) const;
        enum Part { none, whole, left, right, top, bottom };
        Part partAt (juce::Point<float>, int zone) const;
        Shared& shared;
        int playing = -1, held = -1;
        Part part = none;
        Program before;
        std::vector<Zone> originals;
        juce::Point<float> down;
        uint64_t lit[2] {};
        unsigned revision = 0, selection = 0;
    };

    /** La envolvente elegida: sus esquinas se arrastran. */
    class EnvView  : public faces::DragArea
    {
    public:
        explicit EnvView (Shared&);
        void paint (juce::Graphics&) override;
        void show (int which)                       { env = which; repaint(); }
        int env = 0;
        struct Shape { float x[5]; float sustain; };
        Shape shape() const;
    private:
        Shared& shared;
    };

    class FilterView  : public faces::DragArea
    {
    public:
        explicit FilterView (Shared&);
        void paint (juce::Graphics&) override;
        void tick();
    private:
        Shared& shared;
        float seen = 0;
    };

    class LfoView  : public juce::Component
    {
    public:
        explicit LfoView (Shared& s)  : shared (s)  { setInterceptsMouseClicks (false, false); }
        void paint (juce::Graphics&) override;
        int which = 0;
    private:
        Shared& shared;
    };

    /** El camaleón: cambia de color con la nota y saca la lengua al tocarla. */
    class Animal  : public juce::Component
    {
    public:
        explicit Animal (Shared& s)  : shared (s)   { setInterceptsMouseClicks (false, false); }
        void paint (juce::Graphics&) override;
        void tick();
    private:
        Shared& shared;
        juce::Colour now = tone::leaf, goal = tone::leaf;
        unsigned strikes = 0;
        float tongue = 0;
    };
}
