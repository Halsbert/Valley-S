#pragma once

#include "OriginScreens.h"

/** La página FX de ORIGIN 2: arriba, el camino por los siete efectos en sus dos carriles; debajo, la pantalla y los mandos del elegido. */
namespace valley::origin2::ui
{
    /** A dónde va un modulador que se suelta encima de un efecto. */
    inline constexpr int mainFxDest[] = { toDriveAmount, toEqOneHz, toMultibandMix, toChorusDepth, toPhaserCentre, toDelayMix, toReverbMix };
    /** El destino que mueve ese mando de los efectos, o noDest. */
    int fxDestOf (int fxIndex);
    /** El mando, con lo que le suma ahora la matriz. */
    float fxNow (const Shared&, int fxIndex);

    /** La caja de un efecto: su piloto, su nombre y cuánto entra y cuánto sale. Se elige con un clic y se arrastra a otro sitio o al otro carril. */
    class FxModule  : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        FxModule (Shared&, int kind);
        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseEnter (const juce::MouseEvent&) override      { repaint(); }
        void mouseExit (const juce::MouseEvent&) override       { repaint(); }
        bool keyPressed (const juce::KeyPress&) override;
        void focusGained (FocusChangeType) override             { repaint(); }
        void focusLost (FocusChangeType) override               { repaint(); }
        std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;
        void tick();
        bool isOn() const                       { return shared.value (fxp (fxOnParam[kind])) > 0.5f; }
        int getDest() const                     { return mainFxDest[kind]; }

        const int kind;
        std::function<void()> onPick;
        std::function<bool()> chosen;
        std::function<void (juce::Point<int> inParent, bool dropped)> onCarry;
        /** Con las flechas: un sitio a los lados, o al otro carril. */
        std::function<void (int places, int lanes)> onMove;

    private:
        Shared& shared;
        Switch power;
        bool carrying = false;
        float in = 0, out = 0;
        int seen = -1;
        unsigned seenVersion = 0;
    };

    /** Lo que hace el efecto elegido, dibujado con sus propias cuentas. En ámbar lo que se puede mover; en blanco, lo que suena. */
    class FxScreen  : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        explicit FxScreen (Shared&);
        void show (int kind);
        int getShown() const                    { return kind; }
        int getDest() const                     { return mainFxDest[kind]; }
        void paint (juce::Graphics&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseExit (const juce::MouseEvent&) override       { if (std::exchange (over, -1) != -1) repaint(); }
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
        void tick (Listener&, bool heard);

        /** Un tirador: qué mando mueve a los lados y cuál hacia arriba (−1: ninguno), y cuánto vale un punto de pantalla. */
        struct Handle { juce::Point<float> at; int across = -1, up = -1; float perPoint = 0; bool line = false; juce::String label; int wheel = -1; };
        std::vector<Handle> handles() const;

    private:
        juce::Rectangle<float> plot() const     { return getLocalBounds().toFloat().withTrimmedLeft (30.0f).withTrimmedBottom (17.0f); }
        juce::Rectangle<float> curveArea() const        { return plot().withWidth (plot().getHeight()); }
        juce::Rectangle<float> bandArea() const         { return kind == fxDrive ? plot().withTrimmedLeft (curveArea().getWidth() + 10.0f) : plot(); }
        float knob (int fxIndex) const          { return shared.value (fxp (fxIndex)); }
        float now (int fxIndex) const           { return fxNow (shared, fxIndex); }
        double rate() const                     { return juce::jmax (1000.0, shared.synth.getRate()); }
        int find (juce::Point<float>) const;
        float echoHeight (int echo) const;
        float decayAt (float hz) const;
        void endGesture();
        void frequencyAxis (juce::Graphics&, juce::Rectangle<float>) const;
        void frequencyGrid (juce::Graphics&, juce::Rectangle<float>) const;
        void paintSpectrum (juce::Graphics&, juce::Rectangle<float>) const;
        void paintHandles (juce::Graphics&) const;
        void paintDrive (juce::Graphics&);
        void paintEq (juce::Graphics&);
        void paintMultiband (juce::Graphics&);
        void paintChorus (juce::Graphics&);
        void paintPhaser (juce::Graphics&);
        void paintDelay (juce::Graphics&);
        void paintReverb (juce::Graphics&);

        Shared& shared;
        int kind = fxDrive, over = -1, held = -1;
        std::unique_ptr<faces::Link> across, upward;
        float startAcross = 0, startUp = 0;
        juce::Point<float> from;
        bool fine = false;
        std::vector<float> bars;
        std::array<float, numFxParams> seen {};
        std::array<float, 8> seenView {};
        juce::uint32 wheelAt = 0;
    };

    class FxPage  : public juce::Component
    {
    public:
        static constexpr int stripHeight = 140;
        FxPage (Shared&, Listener&);
        void paint (juce::Graphics&) override;
        void paintOverChildren (juce::Graphics&) override;
        void tick (bool heard);
        void show (int kind);
        int getShown() const                    { return shown; }
        /** Lleva un efecto a ese sitio de la fila (0–6) y a ese carril, y los demás se apartan. Un paso de deshacer. */
        void place (int kind, int position, int lane);
        /** Un modulador que se arrastra está en ese punto: parado un momento encima de un efecto que no se ve, se abre. */
        void waitOver (juce::Point<int>);
        FxModule& getModule (int kind) const    { return *modules[kind]; }
        juce::Rectangle<int> cell (int position, int lane) const;
        /** Los mandos de un efecto, para las pruebas. */
        const std::vector<Control*>& getControls (int kind) const   { return controls[(size_t) kind]; }

    private:
        void layOut();
        Still still;
        std::array<int, numFx> order() const;
        int laneOf (int kind) const             { return shared.choice (fxp (fxLane + kind)); }
        Shared& shared;
        Listener& listener;
        juce::OwnedArray<FxModule> modules;
        FxScreen screen_;
        Box level, monoBelow;
        Switch tails, power;
        juce::OwnedArray<Control> owned;
        std::array<std::vector<Control*>, numFx> controls;
        Control *delayTime = nullptr, *delayBeats = nullptr;
        int shown = -1, carried = -1;
        juce::Point<int> carriedAt;
        std::array<int, numFx * 2> seenPlaces {};
        juce::String levels;
        const FxModule* waiting = nullptr;
        juce::uint32 waitingSince = 0;
        int slowly = 0;
    };
}
