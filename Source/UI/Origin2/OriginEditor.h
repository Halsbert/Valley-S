#pragma once

#include "OriginScreens.h"
#include "OriginView.h"

namespace valley::origin2::ui
{
    /** Lo que no se mueve (metal, paneles, letreros), en una imagen a los píxeles de la pantalla. Al cambiar de tamaño se estira la
        que hay y se rehace cuando la ventana se queda quieta. */
    class Still
    {
    public:
        void paint (juce::Graphics&, juce::Component&, const std::function<void (juce::Image&, float scale)>& make);

    private:
        juce::Image image;
        float scale = 0, wanted = 0;
        juce::uint32 since = 0;
    };

    /** El sinte: tres osciladores, el sub y el filtro. */
    class SynthPage  : public juce::Component
    {
    public:
        SynthPage (Shared&, Listener&);
        void paint (juce::Graphics&) override;
        void tick (bool heard);

    private:
        struct Osc
        {
            Osc (Shared&, int index);
            Push before, after, copy;
            Switch power;
            Segments routing;
            TableScreen screen;
            Knob level, tune, fine, pan;
        };
        void copyMenu (int oscillator);
        Shared& shared;
        Listener& listener;
        juce::OwnedArray<Osc> oscs;
        Switch subPower;
        Segments subOctaves, subRouting;
        Knob subKnob;
        Switch filterPower;
        Choice model;
        FilterScreen curve;
        Knob cutoff, resonance, drive, envAmount, keyTrack, mix;
        Still still;
    };

    /** Las dieciséis rutas en una tabla: lo mismo que se ve en los aros de los mandos. */
    class MatrixPage  : public juce::Component
    {
    public:
        explicit MatrixPage (Shared&);
        void paint (juce::Graphics&) override;
        void tick();

    private:
        class Amount;
        struct Row
        {
            Row (Shared&, int index);
            Switch on;
            Push from, to, remove;
            std::unique_ptr<Amount> amount;
            Wire seen;
        };
        void fill (int row);
        Shared& shared;
        juce::OwnedArray<Row> rows;
        Still still;
        unsigned seenVersion = 0;
    };

    class SettingsPage  : public juce::Component
    {
    public:
        SettingsPage (Shared&, std::function<void (float)> onSize);
        void paint (juce::Graphics&) override;
        void tick();

    private:
        Shared& shared;
        Push normal, high, exporting, small, medium, large, largest, folder;
        Box velocityBox, transposeBox, tuneBox, bendBox, voicesBox;
        Still still;
    };

    class EnvPanel  : public juce::Component
    {
    public:
        explicit EnvPanel (Shared&);
        void tick();
        void pick (int envelope);

    private:
        Shared& shared;
        int which = 0;
        juce::OwnedArray<Tab> tabs;
        EnvScreen screen;
        Box attack, decay, sustain, release;
    };

    class LfoPanel  : public juce::Component
    {
    public:
        explicit LfoPanel (Shared&);
        void tick();
        void pick (int lfo);

    private:
        void openTargets();
        Shared& shared;
        int which = 0, current = -1;                        // current: la ruta que mueve Depth
        juce::OwnedArray<Tab> tabs;
        LfoScreen screen;
        Choice shape, division;
        Switch sync;
        Box rate, phase, depth;
        Segments trigger, polarity;
        Push target;
    };

    /** Las teclas y las dos ruedas. Tocan la pista de este instrumento; enseñan también lo que llega de fuera. */
    class Keys  : public juce::MidiKeyboardComponent
    {
    public:
        Keys (Shared&, juce::MidiKeyboardState&);
        void tick();

    private:
        bool mouseDownOnKey (int note, const juce::MouseEvent&) override;
        void drawWhiteNote (int, juce::Graphics&, juce::Rectangle<float>, bool, bool, juce::Colour, juce::Colour) override;
        void drawBlackNote (int, juce::Graphics&, juce::Rectangle<float>, bool, bool, juce::Colour) override;
        bool isLit (int note) const     { return (lit[(size_t) (note >> 5)] >> (note & 31)) & 1u; }
        Shared& shared;
        std::array<juce::uint32, 4> lit {};
    };

    class Wheel  : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        Wheel (Shared&, bool pitch);
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void tick();

    private:
        void send (float);
        Shared& shared;
        bool pitch, carrying = false, turning = false;
        float value = 0, start = 0;
    };

    /** El preset cargado: buscar, pasar al siguiente, abrir y guardar. */
    class PresetBar  : public juce::Component
    {
    public:
        explicit PresetBar (Shared&);
        void resized() override;
        /** Da true si el nombre ha cambiado. */
        bool tick();
        void save();

    private:
        void menu();
        void step (int by);
        void load (const juce::var&);
        void open();
        void write (const juce::File&, const juce::String& name, bool replace);
        Shared& shared;
        Push previous, next, name;
        std::unique_ptr<juce::FileChooser> chooser;
    };

    //==============================================================================
    /** La ventana entera, a 1320 × 880 puntos; la escala la pone quien la contiene. */
    class Canvas  : public juce::Component, private juce::Timer
    {
    public:
        static constexpr int width = 1320, height = 880;
        Canvas (AudioEngine&, Origin2&, std::function<void (float)> onSize);
        ~Canvas() override;
        void paint (juce::Graphics&) override;
        void paintOverChildren (juce::Graphics&) override;
        bool keyPressed (const juce::KeyPress&) override;
        void mouseDown (const juce::MouseEvent&) override       { grabKeyboardFocus(); }
        void showPage (int);
        int getPage() const                                     { return page; }
        /** Un fotograma. Lo llaman el reloj y las pruebas. */
        void tick();
        Shared& getShared()                                     { return shared; }

    private:
        void timerCallback() override                           { if (isShowing()) tick(); }
        void carry (int source, juce::Point<int>, bool dropped);
        int targetAt (juce::Point<int>);
        void say (const juce::String&);

        AudioEngine& audio;
        Origin2& synth;
        te::Plugin::Ptr keep;
        Shared shared;
        Listener listener;
        juce::TooltipWindow tips { this, 700 };

        PresetBar presets;
        Push slotA, slotB, copySlot, compare, saveButton, undoButton, redoButton;
        juce::OwnedArray<Push> pageTabs;
        Segments mode;
        Box voices, glideBox, bend;
        std::unique_ptr<juce::Component> pages[3];
        int page = 0;
        juce::OwnedArray<Knob> macros;
        Knob output;
        OutputMeter meter;
        EnvPanel envelopes;
        LfoPanel lfos;
        Keys keys;
        Wheel pitchWheel, modWheel;

        Still still;
        juce::String message, carriedText;
        juce::uint32 messageUntil = 0, midiUntil = 0;
        juce::Point<int> carriedAt;
        unsigned seenNotes = 0;
        int seenVoices = -1, slowly = 0;
        bool midiLit = false;
    };

    //==============================================================================
    /** Los límites de la ventana. La forma fija es la del contenido, pero el sistema pregunta por la ventana entera: en Windows, con su barra de título y su marco.
        Se descuentan; si no, la proporción sale mal y el teclado queda cortado por abajo. */
    class WindowLimits final  : public juce::BorderedComponentBoundsConstrainer
    {
    public:
        WindowLimits (juce::Component& content, float smallest, float largest);
        juce::ComponentBoundsConstrainer* getWrappedConstrainer() const override    { return &inner; }
        juce::BorderSize<int> getAdditionalBorder() const override;
        std::optional<juce::BorderSize<int>> pretend;           // para probar en Linux el marco de Windows
    private:
        juce::Component& content;
        mutable juce::ComponentBoundsConstrainer inner;
    };
}
