#pragma once

#include "Engine/AudioEngine.h"
#include "Widgets.h"

namespace valley
{
    /**
        Editor de un clip de audio (como la vista de clip de Ableton):

        - Warp: el audio sigue el tempo del proyecto, con modo Beats / Tones / Texture / Re-Pitch /
          Complex / Complex Pro, cada uno con sus ajustes (Preserve, Grain Size, Flux, Formants…)
        - BPM del audio (detectar, ×2, ÷2)
        - Marcadores de warp: doble clic añade, arrastrar mueve, doble clic sobre uno lo borra
        - Transponer (semitonos y cents), ganancia, reverse y loop
    */
    class AudioClipEditor  : public juce::Component,
                             private juce::Timer
    {
    public:
        explicit AudioClipEditor (AudioEngine&);
        ~AudioClipEditor() override;

        void setClip (te::WaveAudioClip*);
        te::WaveAudioClip* getClip() const;

        std::function<void()> onActivated;

        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    private:
        AudioEngine& audio;
        te::EditItemID clipID;
        bool noClip = true;
    public:
        void paintOverChildren (juce::Graphics&) override;
    private:
        std::unique_ptr<te::SmartThumbnail> thumbnail;

        static constexpr int panelWidth = 310;
        static constexpr int modeLabelWidth = 128;
        static constexpr int rulerHeight = 22;

        // Controles
        juce::Label title;
        juce::ToggleButton warpToggle { "Warp" };
        juce::ComboBox modeBox;

        // Ajustes del modo (como en Ableton)
        juce::ComboBox preserveBox, loopModeBox;
        juce::Label preserveLabel, loopModeLabel, modeLabelA, modeLabelB;
        valley::ValleySlider modeSliderA, modeSliderB;
        void layoutModeControls();
        void applyModeParams();
        void refreshModeControls (te::WaveAudioClip&);

        // Groove (con Beats, Tones, Texture y Complex Pro)
        juce::ComboBox grooveBox;
        valley::ValleySlider grooveAmount;
        void refreshGroove (te::WaveAudioClip&);
        void applyGroove();

        juce::Label bpmLabel;
        juce::Slider bpmSlider { juce::Slider::IncDecButtons, juce::Slider::TextBoxLeft };
        juce::TextButton detectButton { valley::txt ("Detectar") }, halfButton { valley::txt ("÷2") }, doubleButton { valley::txt ("×2") };
        juce::TextButton clearMarkersButton { valley::txt ("Quitar marcadores") };

        juce::Label transposeLabel, centsLabel, gainLabel;
        valley::ValleySlider transpose, cents, gain;
        juce::ToggleButton reverseToggle { valley::txt ("Reverse") }, loopToggle { valley::txt ("Loop") };
        juce::Label nudgeLabel;
        juce::TextButton nudgeLeft { valley::txt ("◀") }, nudgeRight { valley::txt ("▶") };

        // Envolventes del clip (como en Ableton)
        juce::TextButton envelopesButton { valley::txt ("Envolventes") };
        juce::ComboBox envParamBox, envLoopBox;
        juce::Array<te::AutomatableParameter::Ptr> envParams;
        void applyEnvelopeLoops (int editedPoint = -1);
        double lastClipLengthBeats = 0.0;
        static constexpr int toolbarHeight = 30;
        static constexpr int envelopeHeight = 110;
        bool showEnvelopes() const   { return envelopesButton.getToggleState(); }
        void refreshEnvelopeParams();
        te::AutomatableParameter* getEnvParam() const;
        juce::Rectangle<int> getEnvelopeArea() const;
        float envValueToY (te::AutomatableParameter&, float) const;
        float yToEnvValue (te::AutomatableParameter&, float) const;
        int envPointAt (juce::Point<int>) const;
        void paintEnvelope (juce::Graphics&);
        int dragEnvPoint = -1;

        // Marcadores de inicio/fin y loop sobre la regla
        enum class Drag { none, warpMarker, start, end, loopStart, loopEnd, loopMove, envPoint, envCurve };
        int curveIndex = -1, curveStartY = 0;   // Alt + arrastrar: curvar un tramo
        float curveStart = 0.0f;
        Drag drag = Drag::none;
        double dragOffset = 0.0;
        juce::Rectangle<int> getRulerArea() const;
        Drag hitRuler (juce::Point<int>) const;
        void showContextMenu (double warpSeconds);

        // Vista de la onda (eje x = tiempo «warpeado» del archivo, en segundos)
        double pixelsPerSecond = 60.0;
        double scrollSeconds = 0.0;
        int dragMarker = -1;

        juce::Rectangle<int> getWaveArea() const;
        float timeToX (double warpSeconds) const;
        double xToTime (float x) const;
        double getSnapSeconds() const;
        int markerAt (juce::Point<int>) const;
        void fitToView();

        void refreshControls();
        void applyPitch();
        void beginTransaction (const juce::String&);
        void timerCallback() override;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AudioClipEditor)
    };
}
