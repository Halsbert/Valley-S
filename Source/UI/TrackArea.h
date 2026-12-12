#pragma once

#include "Engine/AudioEngine.h"

namespace valley
{
    /**
        Zona central: cabeceras de pista a la izquierda y timeline a la derecha.

        En esta primera versión el timeline muestra la regla, la rejilla y el
        cursor de reproducción. Los clips llegan en la fase 1.
    */
    class TrackArea  : public juce::Component,
                       private juce::Timer
    {
    public:
        explicit TrackArea (AudioEngine&);
        ~TrackArea() override;

        void rebuild();

        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;

    private:
        AudioEngine& audio;

        static constexpr int headerWidth = 220;
        static constexpr int rulerHeight = 26;
        static constexpr int trackHeight = 72;
        double pixelsPerBeat = 28.0;

        struct TrackHeader;
        juce::OwnedArray<TrackHeader> headers;

        juce::Rectangle<int> getTimelineBounds() const;
        float beatToX (double beat) const;
        double xToBeat (float x) const;
        void setPositionFromMouse (const juce::MouseEvent&);
        void timerCallback() override;
        float lastPlayheadX = -1.0f;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TrackArea)
    };
}
