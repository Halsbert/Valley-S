#pragma once

#include "OriginBrowser.h"
#include "OriginEffects.h"
#include "OriginFilters.h"
#include "OriginLfoEditor.h"
#include "OriginSources.h"
#include "OriginView.h"
#include "UI/AudioDrop.h"

namespace valley::origin2::ui
{
    /** Un oscilador entero en el sitio de otro, con su tabla y su audio. Al cambiarlos, también lo que los modula: suena igual. */
    void copyOscillator (Shared&, int from, int to, bool swap);

    /** El sinte: tres osciladores, el sub y el filtro. O uno de los osciladores en grande, con todos sus mandos. */
    class SynthPage  : public juce::Component
    {
    public:
        SynthPage (Shared&, Listener&);
        void paint (juce::Graphics&) override;
        /** También los clics de los mandos de dentro: la fuente que se toca es la elegida. */
        void mouseDown (const juce::MouseEvent&) override;
        void tick (bool heard);
        /** −1: los tres. */
        void expand (int oscillator);
        int getExpanded() const                 { return expanded; }
        /** El oscilador que hay en ese punto, o −1. */
        int oscillatorAt (juce::Point<int>) const;
        FilterPanel& getFilters()               { return filters; }
        /** La fuente que hay en ese punto (0–2, los osciladores; 3, el sub), o −1. */
        int sourceAt (juce::Point<int>) const;
        /** Se arrastra audio encima de ese oscilador (−1: de ninguno). */
        void showDrop (int oscillator);

    private:
        void copyMenu (int oscillator, juce::Component& button);
        Shared& shared;
        Listener& listener;
        juce::OwnedArray<OscPanel> oscs;
        std::unique_ptr<OscPanel> editor;       // el que está en grande
        int expanded = -1;
        Switch subPower, subAlone;
        Segments subOctaves;
        Choice subRouting;
        Box subStart;
        Knob subKnob;
        FilterPanel filters;
        bool subFocused = false;
        Still still, largeStill;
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
        class Bend;
        struct Row
        {
            Row (Shared&, int index);
            Switch on;
            Push from, via, to, remove;
            std::unique_ptr<Amount> amount;
            std::unique_ptr<Bend> bend;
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
        /** 0–3, las envolventes; 4, el Follower. */
        void pick (int envelope);

    private:
        Shared& shared;
        int which = 0;
        juce::OwnedArray<Tab> tabs;
        EnvScreen screen;
        Box attack, decay, sustain, release;
        // El Follower, en su pestaña
        FollowScreen level;
        Box gain, rise, fall;
    };

    class LfoPanel  : public juce::Component
    {
    public:
        LfoPanel (Shared&, LfoTools&);
        int getShown() const                    { return which; }
        std::function<void()> onExpand;         // abrir (o cerrar) el editor grande
        std::function<void (int)> onShow;
        void tick();
        /** 0–7, los LFO; 8, el secuenciador. */
        void pick (int lfo);
        void paint (juce::Graphics&) override;

    private:
        void openTargets();
        void openPatterns();
        int source() const                      { return which < numLfos ? fromLfo + which : (int) fromSeq; }
        Shared& shared;
        LfoTools& tools;
        int which = 0, current = -1;                        // current: la ruta que mueve Depth
        juce::OwnedArray<Tab> tabs;
        LfoScreen screen;
        Choice shape, division;
        Switch sync;
        Box rate, phase, soft, depth;
        Segments trigger, polarity;
        Push target, expand, across, levels, snap;
        // El secuenciador
        SeqScreen steps;
        Choice stepRate;
        Box length, glideTime, swing;
        Segments stepTrigger;
        Push patterns;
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
        void open();
        void load (const Presets::Item&);
        void step (int by);
        std::function<void()> onBrowse, onSaved;
        std::function<const std::vector<Presets::Item>&()> getList;

    private:
        void load (const juce::var&);
        void write (const juce::File&, const juce::String& name, bool replace);
        Shared& shared;
        Push previous, next, name;
        std::unique_ptr<juce::FileChooser> chooser;
    };

    //==============================================================================
    /** La ventana entera, a 1320 × 880 puntos; la escala la pone quien la contiene. */
    class Canvas  : public juce::Component, public AudioDropTarget, public juce::FileDragAndDropTarget, private juce::Timer
    {
    public:
        static constexpr int width = 1320, height = 880, numVoicesMost = Engine::numVoices;
        Canvas (AudioEngine&, Origin2&, std::function<void (float)> onSize);
        ~Canvas() override;
        void paint (juce::Graphics&) override;
        void paintOverChildren (juce::Graphics&) override;
        bool keyPressed (const juce::KeyPress&) override;
        void mouseDown (const juce::MouseEvent& e) override     { grabKeyboardFocus(); if (page == 0 && e.eventComponent == this) getSynthPage().mouseDown (e.getEventRelativeTo (&getSynthPage())); }
        void showPage (int);
        int getPage() const                                     { return page; }
        /** Un fotograma. Lo llaman el reloj y las pruebas. */
        void tick();
        Shared& getShared()                                     { return shared; }
        FxPage& getFxPage()                                     { return static_cast<FxPage&> (*pages[3]); }
        EnvPanel& getEnvelopes()                                { return envelopes; }
        LfoEditor& getLfoEditor()                               { return lfoEditor; }
        void openLfoEditor (bool);
        Browser& getBrowser()                                   { return browser; }
        void openBrowser (bool);
        PresetBar& getPresets()                                 { return presets; }
        LfoPanel& getLfos()                                     { return lfos; }
        SynthPage& getSynthPage()                               { return static_cast<SynthPage&> (*pages[0]); }

        // Soltar audio: en el oscilador de debajo del ratón, que pasa a Granular
        double getMaxSeconds() const override                   { return Origin2::maxSampleSeconds; }
        void audioOver (juce::Point<int>, bool over) override;
        bool audioDropped (const AudioPiece&, juce::Point<int>, juce::String& error) override;
        bool isInterestedInFileDrag (const juce::StringArray& files) override   { return audiodrop::hasAudioFiles (files); }
        void fileDragMove (const juce::StringArray&, int x, int y) override     { audioOver ({ x, y }, true); }
        void fileDragExit (const juce::StringArray&) override                   { audioOver ({}, false); }
        void filesDropped (const juce::StringArray& files, int x, int y) override;

    private:
        int dropAt (juce::Point<int>) const;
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
        Box driftBox, varianceBox, voices, glideBox, bend;
        std::unique_ptr<juce::Component> pages[4];        // Synth, Mod Matrix, Settings y FX
        int page = 0;
        juce::OwnedArray<Knob> macros;
        Knob output;
        OutputMeter meter;
        EnvPanel envelopes;
        LfoTools lfoTools;
        juce::String savedTools;
        LfoPanel lfos;
        LfoEditor lfoEditor;
        Browser browser;
        Keys keys;
        Wheel pitchWheel, modWheel;

        Still still;
        juce::String message, carriedText;
        juce::uint32 messageUntil = 0, midiUntil = 0;
        juce::Point<int> carriedAt;
        unsigned seenNotes = 0;
        int seenVoices = -1, seenLimit = numVoicesMost, slowly = 0;
        bool midiLit = false;
    };

    //==============================================================================
    /** Los límites de la ventana. La forma fija es la del contenido, pero el sistema pregunta por la ventana entera: en Windows, con su barra de título y su marco.
        Se descuentan; si no, la proporción sale mal y el teclado queda cortado por abajo. */
    class WindowLimits final  : public juce::BorderedComponentBoundsConstrainer
    {
    public:
        WindowLimits (juce::Component& content, float smallest, float largest, int width = Canvas::width, int height = Canvas::height);
        juce::ComponentBoundsConstrainer* getWrappedConstrainer() const override    { return &inner; }
        juce::BorderSize<int> getAdditionalBorder() const override;
        std::optional<juce::BorderSize<int>> pretend;           // para probar en Linux el marco de Windows
    private:
        juce::Component& content;
        mutable juce::ComponentBoundsConstrainer inner;
    };
}
