#pragma once

#include "Engine/AudioEngine.h"

/** La placa, la pantalla y las teclas de la familia de Bombo, para los módulos de Kickopotamus, Suricaja y Percuspín. */
namespace valley::placa
{
    // Los colores de la placa y la pantalla de Bombo
    inline const juce::Colour board { 0xff1b1f22 }, bezel { 0xff0d0f10 }, lcd1 { 0xffc3ccb6 }, lcd2 { 0xffaab59d },
                       ink { 0xff1a211b }, silk { 0xffebe6d6 }, key1 { 0xfff2eee2 }, key2 { 0xffd6d0bf },
                       accent { 0xffff5a1f };

    inline const char* const noteNames[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

    inline juce::String noteName (int midi)
    {
        // Como Bombo con el Do central en C4 (su ajuste por defecto)
        return juce::String (noteNames[((midi % 12) + 12) % 12]) + juce::String (midi / 12 - 1);
    }

    /** Botón con el aspecto de las teclas de Bombo. */
    struct Key  : public juce::Button
    {
        explicit Key (const juce::String& text)  : juce::Button (text) { setWantsKeyboardFocus (false); }

        bool lit = false;

        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            auto r = getLocalBounds().toFloat().reduced (0.5f, 1.0f);
            const bool on = lit || getToggleState();
            juce::ColourGradient grad (on ? juce::Colour (0xffffb18f) : key1, 0, r.getY(),
                                       on ? accent : key2, 0, r.getBottom(), false);
            g.setGradientFill (grad);
            g.fillRoundedRectangle (r.translated (0, down ? 1.0f : 0.0f), 4.0f);
            g.setColour (on ? juce::Colour (0xffa8380f) : juce::Colour (0xffb9b3a1));
            g.fillRect (r.getX() + 3, r.getBottom() - 1.0f, r.getWidth() - 6, 1.0f);

            if (over && ! down)
            {
                g.setColour (juce::Colours::white.withAlpha (0.18f));
                g.fillRoundedRectangle (r, 4.0f);
            }

            g.setColour (on ? juce::Colour (0xff1a0d06) : juce::Colour (0xff1d2124));
            g.setFont (juce::Font (Fonts::mono (10.5f)).withExtraKerningFactor (0.08f));
            g.drawFittedText (getButtonText(), getLocalBounds().reduced (6, 0).translated (0, down ? 1 : 0),
                              juce::Justification::centred, 1, 0.7f);
        }
    };
}
