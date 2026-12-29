#pragma once

#include "OriginScreens.h"

/** Lo que hay detrás de los osciladores en la ventana de ORIGIN: el camino de la señal, los dos filtros y la saturación. */
namespace valley::origin2::ui
{
    /** Las cuatro fuentes, por su letra: A, B, C y el sub. */
    inline constexpr int numSources_ = numOscs + 1, subSource = numOscs;
    constexpr int routeParamOf (int source)             { return source == subSource ? (int) subRoute : osc (source, oscRoute); }

    /** Un sitio por el que pasa la señal: su nombre, su piloto y las fuentes que entran por él. Se elige con un clic para ver sus mandos, y las letras se arrastran de uno a otro. */
    class PathNode  : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        enum Place { firstFilter, secondFilter, saturation, straight };
        PathNode (Shared&, Place, std::function<void()> onPick);
        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseEnter (const juce::MouseEvent&) override      { repaint(); }
        void mouseExit (const juce::MouseEvent&) override       { repaint(); }
        bool keyPressed (const juce::KeyPress&) override;
        void focusGained (FocusChangeType) override             { repaint(); }
        void focusLost (FocusChangeType) override               { repaint(); }
        std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;
        void tick();
        /** Las que entran por aquí, un bit cada una. */
        unsigned enters() const;
        /** Dónde está la letra de una fuente. Vacío si no entra por aquí. */
        juce::Rectangle<float> chip (int source) const;
        bool isOn() const;
        /** A dónde va un modulador que se suelta aquí: lo principal de este sitio. */
        int getDest() const                     { return place == straight ? (int) noDest : place == saturation ? (int) toSatDrive : filterDest (place, toCutoff); }
        std::function<bool()> chosen;
        /** Se arrastra una letra (−1: se ha soltado): dónde está el ratón, en el panel. */
        std::function<void (int source, juce::Point<int>, bool dropped)> onCarry;
        bool offered = false;                   // se lleva una letra encima
        const Place place;

    private:
        int chipAt (juce::Point<float>) const;
        void showMenu (int source);
        Shared& shared;
        std::function<void()> onPick;
        std::unique_ptr<Switch> power;
        int carried = -1;
        bool carrying = false;
        std::array<int, 5> seen { -1, -1, -1, -1, -1 };
    };

    /** La saturación: a la izquierda, su curva y el trozo que usa la señal; a la derecha, lo que suena y la banda en la que actúa. */
    class SaturationScreen  : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        explicit SaturationScreen (Shared&);
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void tick (Listener&, bool heard);
        /** Lo que el Auto le quita ahora, en dB. */
        float getTrim() const                   { return trim; }
        /** Dónde está la línea de Protect (por debajo, limpio) y la de Tone (por encima, limpio). */
        juce::Point<float> lineAt (bool upper) const;

    private:
        enum Grab { nothing, shape, low, high };
        juce::Rectangle<float> curveArea() const        { return { 0.0f, 0.0f, 136.0f, (float) getHeight() - 17.0f }; }
        juce::Rectangle<float> bandArea() const         { return getLocalBounds().toFloat().withTrimmedLeft (148.0f).withTrimmedBottom (17.0f); }
        int find (juce::Point<float>) const;
        Shared& shared;
        std::array<float, 8> seen {};
        std::vector<float> bars;
        float level = 0, trim = 0;              // el nivel eficaz de lo que entra
        struct Now { float drive = 0, bias = 0, tone = 0, mix = 0; } now;       // con lo que les suma la matriz, mientras suena algo
        std::unique_ptr<faces::Link> across, upward;
        float startAcross = 0, startNote = 0, startUp = 0;
        juce::Point<float> from;
        int over = nothing, held = nothing;
        bool fine = false;
    };

    /** El panel entero. Arriba, el camino; debajo, la pantalla y los mandos del sitio elegido. */
    class FilterPanel  : public juce::Component
    {
    public:
        static constexpr float width = 860.0f, height = 196.0f;
        explicit FilterPanel (Shared&);
        void paint (juce::Graphics&) override;
        void paintOverChildren (juce::Graphics&) override;
        void tick (Listener&, bool heard);
        void drawStill (juce::Image&, juce::Graphics&, float scale, juce::Point<float> at) const;
        /** Qué se edita: 0 y 1, los filtros; 2, la saturación. */
        void show (int place);
        int getShown() const                    { return shown; }
        /** Un modulador que se arrastra está en ese punto del panel. */
        void waitOver (juce::Point<int>);

        /** Como si se eligiera en el menú. */
        void pickModel (int);
        FilterScreen& getScreen()               { return curve; }
        /** De un modelo a otro, en el orden del menú. */
        void stepModel (int by)                 { model.step (by); }

    private:
        void carry (int source, juce::Point<int>, bool dropped);
        PathNode* nodeAt (juce::Point<int>);
        Shared& shared;
        int shown = -1;
        juce::OwnedArray<PathNode> nodes;
        Segments link;
        // Los filtros: los mismos mandos para los dos
        Choice model;
        Push previousModel, nextModel;
        FilterScreen curve;
        Box morph;                              // al lado del modelo: en cada uno hace una cosa, y se llama por su nombre
        Knob cutoff, resonance, drive, envAmount, keyTrack, mix;
        // La saturación
        Segments type;
        SaturationScreen bend;
        Box protect;
        Switch automatic;
        Knob satDriveKnob, bias, tone_, dynamics, satMixKnob, output;
        int seenModel = -1, seenFocus = -2, seenLink = -1, seenTrim = 1000;
        /** Donde estaban los mandos antes de que elegir un modelo los llevara a su sitio: si nadie los ha tocado, el siguiente parte de ahí. */
        struct Trip { int filter = -1; std::array<float, 4> from {}, to {}; } trip;
        unsigned seenRoutes = ~0u;
        int carried = -1;
        juce::Point<int> carriedAt;
        const PathNode* waiting = nullptr;
        juce::uint32 waitingSince = 0;
    };
}
