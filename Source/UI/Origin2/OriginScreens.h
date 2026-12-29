#pragma once

#include "OriginControls.h"

/** Las pantallas de ORIGIN 2. Cada trazo sale de un parámetro o de la señal: en ámbar lo que se puede mover, en blanco lo que se mide. */
namespace valley::origin2::ui
{
    /** Las últimas muestras que han salido del instrumento: para el espectro y para no perder ningún pico. */
    class Listener
    {
    public:
        explicit Listener (Origin2& s)  : synth (s), keep (&s)   { synth.watch (true); }
        ~Listener()                                              { synth.watch (false); }
        /** Lee lo nuevo. Da true si ha llegado algo. */
        bool read();
        float peakLeft = 0, peakRight = 0;                      // desde la lectura anterior
        faces::Spectrum spectrum;

    private:
        Origin2& synth;
        te::Plugin::Ptr keep;
        unsigned last = 0;
        std::vector<float> wave = std::vector<float> ((size_t) faces::Spectrum::size);
    };

    /** La tabla en perspectiva, su nombre y desde dónde se lee. El ciclo en ámbar es el que suena, con su Warp y su Fold. */
    class TableScreen  : public juce::Component
    {
    public:
        /** large: en el editor grande, donde los tres deslizadores son mandos aparte. */
        TableScreen (Shared&, int oscillator, bool large = false);
        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseDown (const juce::MouseEvent& e) override     { position.mouseDown (e.getEventRelativeTo (&position)); }
        void mouseDrag (const juce::MouseEvent& e) override     { position.mouseDrag (e.getEventRelativeTo (&position)); }
        void mouseUp (const juce::MouseEvent& e) override       { position.mouseUp (e.getEventRelativeTo (&position)); }
        void tick();
        void step (int by);                     // la tabla anterior o la siguiente
        void openMenu();

    private:
        /** shaped: con el Warp, el Fold y las vueltas de Sync. */
        juce::Path line (const Table&, float frame, bool shaped = false) const;
        juce::Rectangle<float> scene() const;
        Shared& shared;
        int oscillator;
        bool large;
        Push name;
        Fader position, phase, random;
        std::array<float, 5> shape {};          // lo que dobla el ciclo: si cambia, se vuelve a dibujar
        juce::Image mesh;
        float meshScale = 0;
        const Table* drawn = nullptr;
        float live = -1;
        bool loading = false;
    };

    /** La respuesta calculada de un filtro (se arrastra) y, detrás, el espectro medido de la salida. En la ventana, también la del otro, en blanco. */
    class FilterScreen  : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        explicit FilterScreen (Shared&, bool both = false);
        void show (int filter);
        int getShown() const                    { return which; }
        std::function<void (int)> onPick;       // se ha pulsado el tirador del otro
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void tick (Listener&, bool heard);
        /** Dónde está el tirador de un filtro. */
        juce::Point<float> handle (int filter) const;

    private:
        juce::Rectangle<float> plot() const     { return getLocalBounds().toFloat().withTrimmedLeft (30.0f).withTrimmedBottom (17.0f); }
        juce::Path curve (int filter, float cutoffHz) const;
        bool showsOther() const                 { return both && shared.value (flt (1 - which, fltOn)) > 0.5f; }
        Shared& shared;
        const bool both;
        int which = 0;
        std::array<float, 14> seen {};
        std::vector<float> bars;
        float liveCutoff = 0;
        std::unique_ptr<faces::Link> across, upward;
        float startCut = 0, startRes = 0;
        juce::Point<float> from;
        bool fine = false, near = false;
    };

    /** Una envolvente: sus puntos y sus curvas se arrastran. */
    class EnvScreen  : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        explicit EnvScreen (Shared&);
        void show (int envelope);
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseExit (const juce::MouseEvent&) override       { over = -1; repaint(); }
        void mouseDoubleClick (const juce::MouseEvent&) override;
        void tick();

    private:
        enum Grab { peak, corner, tail, attackBend, decayBend, releaseBend, numGrabs };
        struct Shape { float x[5], sustain; };
        juce::Rectangle<float> plot() const     { return getLocalBounds().toFloat().withTrimmedLeft (30.0f).withTrimmedBottom (1.0f); }
        Shape shape() const;
        juce::Point<float> at (int grab) const;
        int find (juce::Point<float>) const;
        Shared& shared;
        int which = 0, over = -1, held = -1;
        std::unique_ptr<faces::Link> across, upward;
        float startAcross = 0, startUp = 0;
        juce::Point<float> from;
        std::array<float, envParams> seen {};
        float dotX = -1, dotLevel = 0;
    };

    /** Los dieciséis pasos del secuenciador: se arrastra por encima para dibujarlos. */
    class SeqScreen  : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        explicit SeqScreen (Shared&);
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override         { last = -1; repaint(); }
        void mouseDoubleClick (const juce::MouseEvent&) override;
        bool keyPressed (const juce::KeyPress&) override;
        void focusGained (FocusChangeType) override             { repaint(); }
        void focusLost (FocusChangeType) override               { repaint(); }
        void tick();

    private:
        juce::Rectangle<float> plot() const     { return getLocalBounds().toFloat().withTrimmedLeft (30.0f).withTrimmedBottom (1.0f); }
        void put (juce::Point<float>, bool snap);
        Shared& shared;
        std::array<float, numSteps + 1> seen {};
        int last = -1, step = -1, cursor = 0;
        float lastValue = 0;
    };

    /** Lo que ha hecho el Follower en los últimos segundos. */
    class FollowScreen  : public juce::Component
    {
    public:
        explicit FollowScreen (Shared&);
        void paint (juce::Graphics&) override;
        void tick();

    private:
        juce::Rectangle<float> plot() const     { return getLocalBounds().toFloat().withTrimmedLeft (30.0f).withTrimmedBottom (1.0f); }
        Shared& shared;
        std::array<float, 180> history {};      // seis segundos
        size_t at = 0;
        int quiet = 1000;
    };

    /** Un ciclo del LFO y por dónde va. Los que van al azar enseñan lo que ha salido de verdad. */
    class LfoScreen  : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        explicit LfoScreen (Shared&);
        void show (int lfo);
        void paint (juce::Graphics&) override;
        // Con la forma Drawn, se dibuja encima
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override         { last = -1; }
        void tick();

    private:
        juce::Rectangle<float> plot() const     { return getLocalBounds().toFloat().withTrimmedLeft (30.0f).withTrimmedBottom (1.0f); }
        void put (juce::Point<float>, bool snap);
        int last = -1;
        float lastValue = 0;
        Origin2::Shape points {};
        Shared& shared;
        int which = 0;
        std::array<float, lfoParams> seen {};
        float phase = -1, value = 0;
        std::vector<float> history;
    };

    /** El nivel de salida, de −60 a 0 dBFS, con el pico más alto escrito. Un clic lo pone a cero. */
    class OutputMeter  : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        OutputMeter();
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override       { top = -100.0f; repaint(); }
        void tick (Listener&, bool heard);
        static float heightOf (float db);       // 0 (−60) a 1 (0 dBFS)

    private:
        float level[2] { -100, -100 }, hold[2] { -100, -100 }, top = -100;
        int wait[2] {};
    };
}
