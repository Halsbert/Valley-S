#pragma once

#include "Engine/AudioEngine.h"
#include "UI/Widgets.h"

namespace valley
{
    /**
        Mezclador: una columna por pista (como el de Logic o la vista de sesión de
        Ableton) con sus efectos, panorama, fader, vúmetro con pico, mute y solo,
        y a la derecha el máster.
    */
    class MixerView  : public juce::Component,
                       private juce::Timer
    {
    public:
        explicit MixerView (AudioEngine&);
        ~MixerView() override;

        void rebuild();
        /** Suelta todo (antes de cerrar el proyecto). */
        void clear();

        /** Al pulsar los efectos de una columna: abrir sus dispositivos (null = máster). */
        std::function<void (te::AudioTrack*)> onShowDevices;

        void paint (juce::Graphics&) override;
        void resized() override;

        struct Strip;

    private:
        AudioEngine& audio;
        juce::Viewport viewport;
        juce::Component content;
        juce::OwnedArray<Strip> strips;
        std::unique_ptr<Strip> masterStrip;
        juce::String routingSignature;

        void timerCallback() override;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MixerView)
    };
}
