#pragma once

#include "Engine/Origin2/Origin2.h"
#include "UI/Faces/Panel.h"

/** Los colores, la letra, los materiales y los iconos de la ventana de ORIGIN 2: marfil y metal satinado, pantallas de grafito,
    trazos blancos, y ámbar solo para lo que se edita. Todo se calcula aquí; no hay imágenes. */
namespace valley::origin2::ui
{
    namespace tone
    {
        const juce::Colour metal { 0xffd3cbc4 }, text { 0xff1d1a18 }, soft { 0xff50483f }, line { 0xff8e847c }, light { 0xfff4efea },
                           screen { 0xff211f1e }, grid { 0xff3a3633 }, trace { 0xfff1ece6 }, faint { 0xffb0a79f },
                           amber { 0xfff5a35c }, ember { 0xffb04a0c }, groove { 0xff2f2a27 };
    }

    juce::Font font (float size, bool bold = false);
    /** Con la ventana pequeña, la letra crece un poco y los adornos se quitan: antes sobra una marca que falta un nombre. */
    juce::Font font (const juce::Graphics&, float size, bool bold = false);
    bool isSmall (const juce::Graphics&);
    /** Lo que ocupa un texto en una línea. */
    float widthOf (const juce::Font&, const juce::String&);

    // ── Materiales (sobre una imagen, a los píxeles de la pantalla)
    void metal (juce::Image&, float scale, juce::Rectangle<float>);
    void panel (juce::Image&, float scale, juce::Rectangle<float>, float corner = 7.0f);
    void screen (juce::Image&, float scale, juce::Rectangle<float>, float corner = 5.0f);

    /** El cuerpo de un mando: una cúpula de metal satinado, con su canto y su sombra. */
    void knobBody (juce::Graphics&, juce::Point<float> centre, float diameter);
    /** Los ángulos de un mando, en radianes desde arriba. */
    inline constexpr float knobFrom = -2.356194f, knobTo = 2.356194f;
    inline float angleOf (float value)                  { return knobFrom + (knobTo - knobFrom) * juce::jlimit (0.0f, 1.0f, value); }
    juce::Path arc (juce::Point<float> centre, float radius, float fromValue, float toValue);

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

    // ── Piezas dibujadas
    /** Un botón o una casilla de metal, hundida (elegida) o en relieve. */
    void plate (juce::Graphics&, juce::Rectangle<float>, bool pressed, bool hot, float corner = 3.5f);
    /** Una casilla de valor: hueco oscuro si se está editando. */
    void well (juce::Graphics&, juce::Rectangle<float>, bool active, bool hot);
    void focusRing (juce::Graphics&, juce::Rectangle<float>, float corner = 4.0f);
    /** Lo que se dibuje después no se sale de ese hueco. */
    void clipTo (juce::Graphics&, juce::Rectangle<float>, float corner = 5.0f);
    /** Un número de una escala, fuera de la pantalla. */
    void axisText (juce::Graphics&, const juce::String&, juce::Rectangle<float>, juce::Justification);

    enum class Icon { power, left, right, down, copy, grip, undo, redo, more, close, sine, triangle, sawUp, sawDown, square, hold, wander, expand, shrink, play, stop, star, starred, dice };
    void icon (juce::Graphics&, Icon, juce::Rectangle<float>, juce::Colour, float width = 1.4f);
}
