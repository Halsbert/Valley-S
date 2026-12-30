#pragma once

#include "OriginStyle.h"

/** Los mandos de la ventana de ORIGIN. Todos hacen lo mismo: se arrastran (con Shift, fino), doble clic al valor de serie, se escribe
    el valor con su unidad, van con el teclado, y un gesto es un paso de deshacer. Los que se pueden modular enseñan sus rutas y se
    ajustan desde el propio aro. */
namespace valley::origin2::ui
{
    /** Una ruta de la matriz, leída una vez por fotograma. */
    struct Wire
    {
        int source = noSource, dest = noDest;
        float amount = 0;               // −1 a 1
        bool on = true;
        float curve = 0;                // −1 a 1
        int via = noSource;
        bool used() const               { return source != noSource && dest != noDest; }
        bool operator== (const Wire& w) const   { return source == w.source && dest == w.dest && amount == w.amount && on == w.on && curve == w.curve && via == w.via; }
    };

    /** Lo que comparten todos los mandos de una ventana. */
    struct Shared
    {
        Shared (AudioEngine& a, Origin2& s)  : audio (a), synth (s), keep (&s) {}

        float value (int index) const   { return synth.getParam (index).getCurrentValue(); }
        int choice (int index) const    { return juce::roundToInt (value (index)); }
        /** Vuelve a leer la matriz y lo que suena. Da true si las rutas han cambiado. */
        bool refresh();
        std::vector<int> routesTo (int dest) const;
        std::vector<int> routesFrom (int source) const;
        /** Un origen que va de −1 a 1. */
        bool swings (int source) const;
        /** Crea la ruta (o da la que ya hay). −1 si no queda sitio. target: un destino, o uno de targetOf. */
        int connect (int source, int target, float amount = 0.25f);
        // Los mandos de los efectos metidos en la cadena no son destinos hasta que algo los mueve (caben ocho): mientras, llevan un número por detrás de los de verdad
        int targetOf (int insert, const te::AutomatableParameter&) const;
        juce::String nameOf (int target) const;
        /** El destino de verdad. Si hay que dárselo, dentro del paso de deshacer que esté abierto; noDest si no quedan. */
        int destOf (int target);
        void disconnect (int route);
        /** Elige un origen: sus destinos se ven resaltados. */
        void choose (int source);
        void say (const juce::String& text) const       { if (onMessage) onMessage (text); }

        AudioEngine& audio;
        Origin2& synth;
        te::Plugin::Ptr keep;
        std::array<Wire, numRoutes> wires;
        unsigned version = 1;                   // sube cuando cambian las rutas, el origen elegido o lo que se arrastra
        int source = fromLfo, carried = noSource, carriedOver = noDest;
        int hovered = noDest;                   // el destino que tiene el ratón encima: sus orígenes se resaltan
        int focus = 0;                          // la fuente tocada por última vez (0–2, los osciladores; 3, el sub): se ve por dónde va
        bool sounding = false;
        std::array<float, numDests> offset {};  // cuánto mueve ahora mismo la matriz cada destino
        juce::Component* canvas = nullptr;
        std::function<void (const juce::String&)> onMessage;
        /** Arrastrar un origen: empieza, se mueve y se suelta (posición en la ventana). */
        std::function<void (int source, juce::Point<int>, bool dropped)> onCarry;
    };

    /** Escribir un texto encima de cualquier sitio de la ventana: Intro o perder el foco lo dan por bueno, Escape lo deja. */
    void typeOver (Shared&, juce::Component& over, juce::Rectangle<int> area, const juce::String& text, std::function<void (const juce::String&)> done);

    //==============================================================================
    class Control  : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
    {
    public:
        Control (Shared&, int index, const juce::String& name, int dest = noDest);
        ~Control() override;

        /** Para los que cambian de parámetro (la envolvente o el LFO elegidos). */
        void setIndex (int index, int dest = noDest);
        int getIndex() const                    { return link->index; }
        int getDest() const                     { return dest; }
        const fx::ParamSpec& spec() const       { return link->spec(); }
        float real() const                      { return link->value(); }
        juce::String text() const               { return words ? words (link->value()) : link->text(); }
        void setReal (float v)                  { link->set (v); sync(); }
        void typeValue();
        void showMenu();

        /** Si algo ha cambiado desde fuera, se vuelve a dibujar. */
        virtual void sync();
        /** Dónde se escribe el valor. */
        virtual juce::Rectangle<int> valueArea() const          { return getLocalBounds(); }

        std::function<juce::String (float)> words;              // si el valor se escribe de otra manera
        std::function<bool (const juce::String&, float&)> reads;        // y se lee: false si no se entiende
        std::function<void()> onChange;
        float travel = 190.0f;                                  // puntos para recorrerlo entero

        bool isActive() const                   { return held || isTimerRunning(); }
        bool isHot() const                      { return isMouseOverOrDragging (true); }

        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
        void mouseEnter (const juce::MouseEvent&) override      { shared.hovered = dest; repaint(); }
        void mouseExit (const juce::MouseEvent&) override       { if (shared.hovered == dest) shared.hovered = noDest; repaint(); }
        bool keyPressed (const juce::KeyPress&) override;
        void focusGained (FocusChangeType) override             { repaint(); }
        void focusLost (FocusChangeType) override               { repaint(); }
        std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

    protected:
        /** La ruta que se coge en ese punto (−1: ninguna, se mueve el mando). */
        virtual int routeAt (juce::Point<float>) const          { return -1; }
        float shown() const                     { return seen; }
        /** Lo que hay que escribir: el valor, o la cantidad de la ruta que se está moviendo. */
        juce::String label() const;
        virtual void nudge (float steps, bool fine);
        bool showsFocus() const                 { return hasKeyboardFocus (false) && byKeyboard; }
        /** Un valor escrito; mientras se edita, sobre negro y en ámbar. */
        void paintValue (juce::Graphics&, juce::Rectangle<float>, float size, juce::Justification = juce::Justification::centred, bool onScreen = false);

        Shared& shared;
        std::unique_ptr<faces::Link> link;
        int dest = noDest;
        bool byKeyboard = false;

    private:
        void timerCallback() override;          // la rueda: el gesto acaba cuando se para
        void finish();

        std::unique_ptr<faces::Link> held;      // lo que se está moviendo: el parámetro o la cantidad de una ruta
        int heldRoute = -1;
        juce::Point<float> from;
        float base = 0;
        bool wasFine = false, moved = false;
        float seen = -1, seenOffset = 0;
        unsigned seenVersion = 0;
    };

    //==============================================================================
    class Knob  : public Control
    {
    public:
        /** ring: con su aro de valor (los principales); si no, solo las marcas. */
        Knob (Shared&, int index, const juce::String& name, int dest, float diameter, bool ring = false);
        void paint (juce::Graphics&) override;
        juce::Rectangle<int> valueArea() const override;
        float from = 0.0f;                      // desde dónde se llena el aro
        /** Si el nombre se puede cambiar (las macros): doble clic encima. */
        std::function<void (const juce::String&)> onRename;
        std::function<juce::String()> title;
        int carries = noSource;                 // las macros también son un origen: se arrastran desde el nombre
        void mouseDoubleClick (const juce::MouseEvent&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseMove (const juce::MouseEvent&) override;

    protected:
        int routeAt (juce::Point<float>) const override;

    private:
        juce::Point<float> centre() const;
        juce::Rectangle<float> nameArea() const;
        float diameter;
        bool ring, carrying = false;
    };

    /** Un deslizador fino, para dentro de una pantalla: nombre, valor y raya. */
    class Fader  : public Control
    {
    public:
        Fader (Shared&, int index, const juce::String& name, int dest = noDest);
        void paint (juce::Graphics&) override;
        juce::Rectangle<int> valueArea() const override         { return getLocalBounds().removeFromTop (17).removeFromRight (getWidth() * 3 / 5); }
    };

    /** Nombre y valor en una línea, dentro de una pantalla: para los que no caben como deslizador. */
    class Readout  : public Control
    {
    public:
        Readout (Shared&, int index, const juce::String& name, int dest = noDest);
        void paint (juce::Graphics&) override;
        /** Los que se encienden y se apagan, con un clic. */
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        juce::Rectangle<int> valueArea() const override;

    private:
        bool isSwitch() const                   { return spec().unit == fx::Unit::toggle; }
    };

    /** Nombre y casilla: se arrastra arriba y abajo. */
    class Box  : public Control
    {
    public:
        Box (Shared&, int index, const juce::String& name, int labelWidth, int dest = noDest);
        void paint (juce::Graphics&) override;
        juce::Rectangle<int> valueArea() const override         { return getLocalBounds().withTrimmedLeft (labelWidth); }

    private:
        int labelWidth;
    };

    /** Un desplegable. */
    class Choice  : public Control
    {
    public:
        Choice (Shared&, int index, const juce::String& name, bool onScreen = false);
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override       {}
        void mouseUp (const juce::MouseEvent&) override         {}
        void mouseDoubleClick (const juce::MouseEvent&) override {}
        void open();
        /** A la siguiente o a la anterior, en el orden en que salen en el menú. */
        void step (int by);
        bool flat = false;                      // solo el texto y la flecha: en la cabecera de un panel
        float textSize = 12.5f;
        /** Si las opciones van en grupos: el nombre del grupo de cada una. */
        std::function<juce::String (int)> group;
        /** Con esto, cada grupo es un menú aparte, y la opción se llama en él de otra manera. */
        std::function<juce::String (int)> brief;
        std::function<juce::String (int)> about;        // lo que dice el grupo de esa opción, arriba de su menú
        /** Las que no valen ahora salen apagadas. */
        std::function<bool (int)> allowed;
        std::vector<int> order;                 // en qué orden salen, si no es el de siempre
        std::function<void (int)> onPick;       // si elegir una hace algo más que cambiar el parámetro

    protected:
        /** La rueda y las flechas, por el orden del menú. */
        void nudge (float steps, bool) override     { step (steps > 0 ? 1 : -1); }

    private:
        void pick (int option);
        bool onScreen;
    };

    /** Opciones una al lado de otra, con texto o con icono. */
    class Segments  : public Control
    {
    public:
        Segments (Shared&, int index, const juce::String& name, juce::StringArray labels, std::vector<Icon> icons = {});
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override       {}
        void mouseUp (const juce::MouseEvent&) override         {}
        void mouseDoubleClick (const juce::MouseEvent&) override {}

    private:
        juce::StringArray labels;
        std::vector<Icon> icons;
    };

    /** Encendido y apagado: el piloto de una fuente, o una casilla con su texto. */
    class Switch  : public Control
    {
    public:
        Switch (Shared&, int index, const juce::String& name, const juce::String& label = {});
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override       {}
        void mouseUp (const juce::MouseEvent&) override         {}
        void mouseDoubleClick (const juce::MouseEvent&) override {}

    private:
        juce::String label;
    };

    //==============================================================================
    /** Un botón que no es un parámetro. */
    class Push  : public juce::Button
    {
    public:
        Push (const juce::String& name, const juce::String& tip, std::optional<Icon> = {});
        void paintButton (juce::Graphics&, bool over, bool down) override;
        bool flat = false, onScreen = false, lit = false;       // flat: solo el icono. lit: en ámbar
        std::optional<Icon> icon;
        float textSize = 13.0f;
        bool toLeft = false;                                    // el texto, pegado a la izquierda: en una lista
    };

    /** La pestaña de un origen (ENV 1, LFO 3…): se elige con un clic y se arrastra hasta un mando para modularlo. */
    class Tab  : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        Tab (Shared&, int source, const juce::String& label, std::function<void()> onPick);
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseEnter (const juce::MouseEvent&) override      { repaint(); }
        void mouseExit (const juce::MouseEvent&) override       { repaint(); }
        bool keyPressed (const juce::KeyPress&) override;
        void focusGained (FocusChangeType) override             { repaint(); }
        void focusLost (FocusChangeType) override               { repaint(); }
        std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;
        void sync();
        std::function<bool()> chosen;

    private:
        void showMenu();
        Shared& shared;
        int source;
        juce::String label;
        std::function<void()> onPick;
        bool carrying = false, feeds = false;       // feeds: mueve el mando que tiene el ratón encima
        unsigned seenVersion = 0;
    };

    /** El desplegable del camino de una fuente: en su orden, con los nombres cortos, y sin «los dos» si van en serie, que ahí es lo mismo que entrar por el primero. */
    void routeChoice (Shared&, Choice&);
    /** Una letra por oscilador. */
    inline juce::String letterOf (int oscillator)       { return juce::String::charToString ((juce::juce_wchar) ('A' + oscillator)); }
    /** Los destinos en submenús (OSC A, Filter, ENV 1…), también los mandos de los efectos metidos en la cadena. done recibe el elegido (Shared::targetOf). */
    juce::PopupMenu destinationMenu (const Shared&, int ticked, std::function<void (int)> done);
    /** Los orígenes, separados en los que son de cada nota y los que son de todas. none: con «None» delante. */
    juce::PopupMenu sourceMenu (const Shared&, int ticked, std::function<void (int)> done, bool none = false);
    juce::String sourceName (const Origin2&, int source);
}
