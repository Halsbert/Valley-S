#pragma once

#include "OriginScreens.h"

/** Los tres osciladores en la ventana de ORIGIN 2: la pantalla de cada motor y el panel con sus mandos. */
namespace valley::origin2::ui
{
    /** El audio del que salen los granos: la onda, desde dónde se cogen y los que están sonando. */
    class GrainScreen  : public juce::Component
    {
    public:
        GrainScreen (Shared&, int oscillator, bool large = false);
        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void tick();
        void step (int by);                     // la textura anterior o la siguiente
        void openMenu();

    private:
        juce::Rectangle<float> plot() const;
        void load();
        Shared& shared;
        int oscillator;
        bool large;
        Push name, hear;
        Readout position, size, density, spray, jitter, pitch, shape, freeze;
        juce::Image wave;
        float waveScale = 0;
        const Texture* drawn = nullptr;
        bool loading = false, missing = false;
        struct Dot { float place = 0, size = 0; };
        std::array<Dot, maxGrains> dots {};
        float at = -1, spread = -1;
        std::unique_ptr<faces::Link> held;
        std::unique_ptr<juce::FileChooser> chooser;
        juce::Component::SafePointer<juce::Component> self { this };
    };

    /** Los parciales tal como los calcula el motor, de −60 a 0 dB: cada barra en su sitio, también con Stretch. */
    class PartialScreen  : public juce::Component
    {
    public:
        PartialScreen (Shared&, int oscillator, bool large = false);
        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void tick();

    private:
        juce::Rectangle<float> plot() const;
        float xOf (float partial) const;        // el sitio de un parcial (con decimales) en la pantalla
        Shared& shared;
        int oscillator;
        bool large;
        Readout count, focusValue, stretchValue;
        Fader position, tiltFader, balance;
        std::array<float, 7> seen {};
        std::unique_ptr<faces::Link> held;
    };

    /** Un oscilador: su motor, su pantalla y sus mandos. En la fila de tres, lo de cada día; en grande, todo, cada cosa con su nombre. */
    class OscPanel  : public juce::Component
    {
    public:
        static constexpr float smallWidth = 361.0f, smallHeight = 292.0f, largeWidth = 1092.0f, largeHeight = 492.0f;
        OscPanel (Shared&, int oscillator, bool large);
        void paint (juce::Graphics&) override;
        void tick (bool heard);                 // heard: suena, según los Solo
        /** Lo que no se mueve, sobre la imagen de fondo de la página. */
        void drawStill (juce::Image&, juce::Graphics&, float scale, juce::Point<float> at) const;
        std::function<void()> onExpand, onCopy;
        Push copy;
        bool audioOver = false;                 // se arrastra audio encima

    private:
        void show (int engine);
        juce::Component* screenOf (int engine);
        juce::String about() const;             // en grande: qué hace la modulación elegida
        juce::String aboutWarp() const;
        Shared& shared;
        const int oscillator;
        const bool large;
        int engine = -1;
        Choice motor;
        Push before, after, expand;
        Switch solo, power;
        TableScreen table;
        GrainScreen grains;
        PartialScreen partialScreen;
        Knob level, tune, fine, pan;
        Choice routing;
        Box unison, detune, width, fold, modAmount, warpAmount;
        Choice modType, modSource, warpType;
        struct Extra { std::unique_ptr<Control> control; int engines; };        // engines: en cuáles sale (un bit cada uno)
        std::vector<Extra> extras;
        juce::String seenAbout;
        bool focused = false;                   // es la fuente elegida: se ve su camino en el panel de los filtros
    };
}
