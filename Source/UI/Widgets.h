#pragma once

#include <JuceHeader.h>

/*
    Valley S. · controles pequeños que se usan en varios sitios.
*/
namespace valley
{
    /** Deslizador que no se mueve con el clic derecho: ese clic abre su menú (si lo tiene). */
    class ValleySlider  : public juce::Slider
    {
    public:
        using juce::Slider::Slider;

        /** Menú del clic derecho (si no hay, el clic derecho no hace nada). */
        std::function<void (const juce::MouseEvent&)> onRightClick;

        void mouseDown (const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu())
            {
                rightClicked = true;

                if (onRightClick)
                    onRightClick (e);

                return;
            }

            rightClicked = false;
            juce::Slider::mouseDown (e);
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (! rightClicked)
                juce::Slider::mouseDrag (e);
        }

        void mouseUp (const juce::MouseEvent& e) override
        {
            if (! rightClicked)
                juce::Slider::mouseUp (e);

            rightClicked = false;
        }

        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            if (! e.mods.isPopupMenu())
                juce::Slider::mouseDoubleClick (e);
        }

    private:
        bool rightClicked = false;
    };
}
