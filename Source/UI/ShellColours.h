#pragma once
#include "Common.h"

// Sólo la ventana de trabajo. Los editores nativos conservan Colours y su tema.
namespace valley::ShellColours
{
    using namespace valley::Colours;
    inline const juce::Colour background { 0xff090909 };
    inline const juce::Colour panel { 0xff101010 };
    inline const juce::Colour panelLight { 0xff191919 };
    inline const juce::Colour panelHi { 0xff2b2a29 };
    inline const juce::Colour chrome { 0xff0c0c0c };
    inline const juce::Colour line { 0xff272726 };
    inline const juce::Colour outline { 0xff424140 };
    inline const juce::Colour text { 0xffdedbd5 };
    inline const juce::Colour textDim { 0xffbdbbb7 };
    inline const juce::Colour textFaint { 0xff999894 };
    inline const juce::Colour accent { 0xffe5e0d8 };
    inline const juce::Colour accentAlt { 0xffc9c4bb };
    inline const juce::Colour play { 0xffe5e0d8 };
    inline const juce::Colour record { 0xffcf5f62 };
    inline const juce::Colour gridBar { 0xff302f2e };
    inline const juce::Colour gridBeat { 0xff1b1b1b };
    inline const juce::Colour meterDark { 0xff27342a };
}
