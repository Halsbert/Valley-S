#pragma once

#include "Common.h"

namespace valley
{
    /** Aspecto visual de Valley S.: oscuro, plano y con un acento ámbar. */
    class ValleyLookAndFeel  : public juce::LookAndFeel_V4
    {
    public:
        ValleyLookAndFeel()
        {
            using namespace juce;

            setColourScheme ({ Colours::background, Colours::panel, Colours::panelLight,
                               Colours::outline, Colours::text, Colours::accent,
                               Colours::background, Colours::accent, Colours::text });

            setColour (ResizableWindow::backgroundColourId,     Colours::background);
            setColour (DocumentWindow::textColourId,            Colours::text);
            setColour (TextButton::buttonColourId,              Colours::panelLight);
            setColour (TextButton::buttonOnColourId,            Colours::accent);
            setColour (TextButton::textColourOffId,             Colours::text);
            setColour (TextButton::textColourOnId,              Colours::background);
            setColour (Label::textColourId,                     Colours::text);
            setColour (Slider::thumbColourId,                   Colours::accent);
            setColour (Slider::trackColourId,                   Colours::accent.withAlpha (0.7f));
            setColour (Slider::backgroundColourId,              Colours::panelLight);
            setColour (Slider::rotarySliderFillColourId,        Colours::accent);
            setColour (Slider::rotarySliderOutlineColourId,     Colours::panelLight);
            setColour (Slider::textBoxTextColourId,             Colours::text);
            setColour (Slider::textBoxOutlineColourId,          Colours::outline);
            setColour (Slider::textBoxBackgroundColourId,       Colours::background);
            setColour (ComboBox::backgroundColourId,            Colours::panelLight);
            setColour (ComboBox::outlineColourId,               Colours::outline);
            setColour (ComboBox::textColourId,                  Colours::text);
            setColour (PopupMenu::backgroundColourId,           Colours::panel);
            setColour (PopupMenu::highlightedBackgroundColourId, Colours::accent);
            setColour (PopupMenu::highlightedTextColourId,      Colours::background);
            setColour (TextEditor::backgroundColourId,          Colours::background);
            setColour (TextEditor::outlineColourId,             Colours::outline);
            setColour (TextEditor::textColourId,                Colours::text);
            setColour (ToggleButton::textColourId,              Colours::text);
            setColour (ToggleButton::tickColourId,              Colours::accent);
            setColour (ScrollBar::thumbColourId,                Colours::outline.brighter (0.2f));
            setColour (ScrollBar::backgroundColourId,           Colours::panel);
            setColour (MidiKeyboardComponent::keyDownOverlayColourId,  Colours::accent.withAlpha (0.8f));
            setColour (MidiKeyboardComponent::mouseOverKeyOverlayColourId, Colours::accent.withAlpha (0.3f));
        }

        void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& base,
                                   bool highlighted, bool down) override
        {
            auto r = b.getLocalBounds().toFloat().reduced (0.5f);
            auto c = base;

            if (down)               c = c.brighter (0.15f);
            else if (highlighted)   c = c.brighter (0.07f);

            g.setColour (c);
            g.fillRoundedRectangle (r, 4.0f);
            g.setColour (Colours::outline);
            g.drawRoundedRectangle (r, 4.0f, 1.0f);
        }

        void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                               float startAngle, float endAngle, juce::Slider&) override
        {
            using namespace juce;
            auto bounds = Rectangle<int> (x, y, w, h).toFloat().reduced (4.0f);
            auto radius = jmin (bounds.getWidth(), bounds.getHeight()) / 2.0f;
            auto centre = bounds.getCentre();
            auto angle  = startAngle + pos * (endAngle - startAngle);
            auto lineW  = jmax (2.0f, radius * 0.16f);
            auto arcR   = radius - lineW * 0.5f;

            Path bg;
            bg.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
            g.setColour (Colours::background);
            g.strokePath (bg, PathStrokeType (lineW, PathStrokeType::curved, PathStrokeType::rounded));

            Path fg;
            fg.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, startAngle, angle, true);
            g.setColour (Colours::accent);
            g.strokePath (fg, PathStrokeType (lineW, PathStrokeType::curved, PathStrokeType::rounded));

            g.setColour (Colours::text);
            auto tip = centre.getPointOnCircumference (arcR * 0.65f, angle);
            g.drawLine ({ centre, tip }, 2.0f);
        }
    };
}
