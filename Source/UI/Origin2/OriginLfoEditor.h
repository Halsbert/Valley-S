#pragma once

#include "OriginScreens.h"

/** El editor de los LFO de ORIGIN: puntos libres y curvas, en su hueco de abajo o en grande. */
namespace valley::origin2::ui
{
    /** La herramienta y la rejilla. Las comparten la pantalla pequeña y la grande. */
    struct LfoTools
    {
        enum Tool { points, freehand, step, rampUp, rampDown, bump, gate, numTools };
        int tool = points, across = 8, levels = 4;
        bool snap = false;                  // los puntos van libres: la rejilla se ve, y solo tira de ellos si se pide

        /** Lo último que se eligió vale para todas las ventanas. */
        juce::String text() const               { return juce::String (across) + " " + juce::String (levels) + " " + juce::String (snap ? 1 : 0); }
        void read (const juce::String&);
    };
    /** El menú de columnas o de filas. */
    void gridMenu (juce::Component& parent, Push& button, LfoTools&, bool columns);

    /** Un ciclo del LFO y por dónde va. Se edita encima, sea cual sea la forma: al tocar una de las de siempre se convierte en dibujada. */
    class LfoScreen  : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        LfoScreen (Shared&, LfoTools&, bool large);
        void show (int lfo);
        void paint (juce::Graphics&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseExit (const juce::MouseEvent&) override       { setOver (-1); }
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        bool keyPressed (const juce::KeyPress&) override;
        void focusGained (FocusChangeType) override             { repaint(); }
        void focusLost (FocusChangeType) override               { repaint(); }
        void tick();

        // Lo que hacen también los botones del editor grande. Cada cosa, un paso de deshacer
        void flipAcross();
        void flipUp();
        void duplicate();
        void copy() const;
        void paste();
        void shapesMenu (juce::Component& button);
        void save (juce::Component& over);
        bool isEditable() const;
        /** La forma que se ve: la dibujada, o los puntos de la que haya. */
        LfoCurve current() const;
        /** Dónde está un punto, y dónde el tirador de la curva de un tramo. */
        juce::Point<float> pointAt (int index) const            { const auto& p = seenCurve.points[(size_t) index]; return place (p.x, p.y); }
        juce::Point<float> handleAt (int segment) const;

    private:
        juce::Rectangle<float> plot() const     { return getLocalBounds().toFloat().withTrimmedLeft (30.0f).withTrimmedBottom (large ? 16.0f : 1.0f); }
        juce::Rectangle<float> inner() const    { return plot().reduced (large ? 10.0f : 7.0f, large ? 14.0f : 10.0f); }          // que los puntos de los bordes se vean enteros
        juce::Point<float> place (float x, float y) const       { const auto r = inner(); return { r.getX() + x * r.getWidth(), r.getCentreY() - y * r.getHeight() * 0.5f }; }
        juce::Point<float> valueAt (juce::Point<float>) const;  // x de 0 a 1, y de −1 a 1
        bool bends (int segment) const;                         // si ese tramo tiene tirador
        /** −1: nada; 0–127, un punto; 1000 en adelante, el tirador de un tramo. */
        int find (juce::Point<float>) const;
        void setOver (int);
        juce::Point<float> snapped (juce::Point<float>, bool snap) const;
        void commit (const LfoCurve&, const juce::String& name);
        void endGesture();
        void stampAt (juce::Point<float>, bool snap);
        void select (int only);
        bool anySelected() const                { return std::find (selected.begin(), selected.end(), true) != selected.end(); }
        void pointMenu (int index);
        void showMenu();

        Shared& shared;
        LfoTools& tools;
        const bool large;
        int which = 0;
        std::array<float, lfoParams> seen {};
        float phase = -1;
        std::vector<float> history;
        LfoCurve seenCurve, start;
        std::vector<bool> selected;
        int over = -1, held = -1;
        bool sweeping = false, begun = false, stamping = false;
        juce::Point<float> from, sweepTo, lastValue;
        juce::Rectangle<float> sweep() const    { return juce::Rectangle<float> (from, sweepTo); }
        std::unique_ptr<te::Edit::UndoTransactionInhibitor> together;
        std::array<int, 4> seenTools {};
    };

    /** El mismo LFO, ocupando la página: herramientas, rejilla, formas guardadas, Delay y Rise. */
    class LfoEditor  : public juce::Component
    {
    public:
        LfoEditor (Shared&, LfoTools&);
        void show (int lfo);
        void paint (juce::Graphics&) override;
        void tick();
        LfoScreen& getScreen()                  { return screen_; }
        std::function<void()> onClose;

    private:
        Shared& shared;
        LfoTools& tools;
        int which = 0;
        LfoScreen screen_;
        juce::OwnedArray<Push> toolButtons;
        Push across, levels, snap, mirror, invert, twice, shapes, saveShape, close;
        Box delay, rise;
        Still still;
    };
}
