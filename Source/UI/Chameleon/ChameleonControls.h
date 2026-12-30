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
        Shared (AudioEngine& a, Chameleon& s)  : audio (a), synth (s), keep (&s), follow (a.getSettings().getBoolValue ("chameleonFollow", true)) {}

        const Program& program() const              { return synth.getProgram(); }
        /** Cambia el programa. Mientras se arrastra, commit falso: se oye, pero no se apunta para deshacer hasta el final. */
        void edit (const std::function<void (Program&)>&, const juce::String& name, bool commit = true);
        /** Las zonas elegidas; en la vista rápida, la suya. */
        std::vector<int> chosen() const;
        /** Las que cambian al mover algo: las elegidas o, con All Zones, todas. La primera es la que se ve. Si no hay ninguna elegida, la última que ha sonado. */
        std::vector<int> edited() const;
        /** Cambia la que se ve, y a las demás de edited() les hace lo mismo: lo que ella suba, o el rato que se mueva su principio. Las diferencias entre ellas se quedan. */
        void editZones (const std::function<void (Zone&)>&, const juce::String& name, bool commit = true);
        /** Cada una por su cuenta, con su muestra (vacía si aún se está leyendo). */
        void eachZone (const std::function<void (Zone&, const Sample*)>&, const juce::String& name);
        const Zone* zone() const;                   // la que se ve
        int front() const;                          // y su número, o −1
        std::shared_ptr<const Sample> sample() const;
        void choose (int zone, bool more = false);
        void say (const juce::String& t) const      { if (onMessage) onMessage (t); }
        /** La pista de este instrumento pasa a ser la elegida, que es la que se toca. */
        void reach();
        /** Mientras se aguanta, suena esa zona (en los cortes, ese corte) sola. −1: calla. */
        void listen (int zone, float velocity = 0.8f);
        bool isListening() const                    { return listening >= 0; }
        /** La nota que acaba de sonar trae su zona a la vista, si se quiere y no se está moviendo nada. */
        void followNotes();
        void setFollow (bool b)                     { follow = b; audio.getSettings().setValue ("chameleonFollow", b); }
        bool isFollowing() const                    { return follow; }
        /** Mover un mando del filtro lo enciende, en el mismo paso de deshacer. */
        void wakeFilter();
        float value (int param) const               { return synth.getParam (param).getCurrentValue(); }

        AudioEngine& audio;
        Chameleon& synth;
        te::Plugin::Ptr keep;
        std::vector<int> selected { 0 };
        bool everyZone = false, busy = false;       // busy: se está arrastrando algo de una zona
        unsigned selection = 1;                     // sube al elegir otra zona
        std::function<void (const juce::String&)> onMessage;

    private:
        std::vector<Zone> before;                   // las zonas al empezar a arrastrar
        int listening = -1;
        juce::uint32 since = 0;
        unsigned strikes = 0;
        bool follow = true;
    };

    /** Lo que un mando que ahora no hace nada tiene que decir: vacío, si sí hace. Lo enseña apagado, y al tocarlo lo explica. */
    using Idle = std::function<juce::String()>;

    void typeOver (juce::Component& over, juce::Rectangle<int> area, const juce::String& text, std::function<void (const juce::String&)> done);

    /** Una perilla de un parámetro. */
    class Knob  : public faces::Dial
    {
    public:
        Knob (Shared&, int index, const juce::String& name, float size = 34.0f, bool centred = false);
        void paint (juce::Graphics&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        Idle idle;
        std::function<void()> touched;              // al empezar a moverlo, dentro del mismo paso de deshacer
    private:
        void typeValue();
        Shared& owner;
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

    /** Las opciones de un parámetro, todas a la vista. */
    class Segments  : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        Segments (Shared&, int param, const juce::String& name);
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseMove (const juce::MouseEvent& e) override     { const int h = at (e.position); if (std::exchange (hover, h) != h) repaint(); }
        void mouseExit (const juce::MouseEvent&) override       { hover = -1; repaint(); }
        void sync()                                 { const int now = juce::roundToInt (shared.value (param)); if (std::exchange (last, now) != now) repaint(); }
        juce::Rectangle<float> cell (int) const;
    private:
        int at (juce::Point<float>) const;
        juce::StringArray items() const             { return shared.synth.getSpecs()[(size_t) param].choices; }
        Shared& shared;
        int param, last = -1, hover = -1;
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
        void mouseUp (const juce::MouseEvent& e) override
        {
            repaint();
            if (! getLocalBounds().contains (e.getPosition()) || e.mods.isPopupMenu()) return;
            if (const auto why = idle ? idle() : juce::String(); why.isNotEmpty()) { if (say) say (why); }
            else if (onClick) onClick();
        }
        void mouseDown (const juce::MouseEvent&) override       { repaint(); }
        void mouseEnter (const juce::MouseEvent&) override      { repaint(); }
        void mouseExit (const juce::MouseEvent&) override       { repaint(); }
        std::function<void()> onClick;
        std::function<bool()> lit;
        Idle idle;
        std::function<void (const juce::String&)> say;
    };

    /** Escuchar lo que se ve: suena mientras se aguanta. */
    class PlayButton  : public Push
    {
    public:
        explicit PlayButton (Shared&);
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override         { shared.listen (-1); repaint(); }
    private:
        Shared& shared;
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
        Idle idle;
        std::function<void (const juce::String&)> say;
        std::function<void (bool)> holding;         // mientras se arrastra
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
        int handleAt (juce::Point<float>) const;
        bool isHolding() const                      { return held != nothing; }

    private:
        int sliceAt (float x) const;
        juce::String timeOf (int sample) const;
        void drag (double at, bool commit);
        void measure();
        juce::Rectangle<float> area() const         { return getLocalBounds().toFloat().reduced (1.0f).withTrimmedBottom (17.0f).withTrimmedTop (15.0f); }
        Shared& shared;
        double from = 0, to = 1;                    // lo que se ve, de 0 a 1
        std::weak_ptr<const Sample> measured;
        std::vector<std::pair<float, float>> blocks[2];
        int held = nothing, hover = nothing;
        double heldFrom = 0, heldTo = 0, grabbed = 0, offset = 0;
        int heldAt = 0;                             // dónde está lo que se arrastra, en muestras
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
        bool isHolding() const                      { return held >= 0 || playing >= 0; }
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
        juce::Point<float> clicked { -100, -100 };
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
        void mouseDown (const juce::MouseEvent&) override;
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
