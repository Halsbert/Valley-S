#pragma once

#include "ChameleonControls.h"

namespace valley::chameleon::ui
{
    /** La ventana entera, a tamaño fijo: el editor la escala. */
    class Canvas  : public juce::Component, public AudioDropTarget, public juce::FileDragAndDropTarget, private juce::Timer
    {
    public:
        static constexpr int width = 1200, height = 740;
        Canvas (AudioEngine&, Chameleon&);

        void paint (juce::Graphics&) override;
        void resized() override;
        bool keyPressed (const juce::KeyPress&) override;
        void mouseDown (const juce::MouseEvent&) override       { grabKeyboardFocus(); }
        void tick();

        // Soltar audio y carpetas
        double getMaxSeconds() const override                   { return Chameleon::maxSampleSeconds; }
        void audioOver (juce::Point<int>, bool over) override;
        bool audioDropped (const AudioPiece&, juce::Point<int>, juce::String& error) override;
        bool isInterestedInFileDrag (const juce::StringArray&) override;
        void fileDragEnter (const juce::StringArray&, int x, int y) override    { audioOver ({ x, y }, true); }
        void fileDragMove (const juce::StringArray&, int x, int y) override     { audioOver ({ x, y }, true); }
        void fileDragExit (const juce::StringArray&) override                   { audioOver ({}, false); }
        void filesDropped (const juce::StringArray&, int x, int y) override;

        /** Reparte archivos y carpetas; articulation −1: la primera. */
        void import (const juce::Array<juce::File>&, int articulation = 0);
        void showQuick (bool);
        Shared& getShared()                                     { return shared; }
        WaveView& getWave()                                     { return wave; }
        KeyMap& getMap()                                        { return map; }
        juce::String getMessage() const                         { return message; }

    private:
        void timerCallback() override                           { if (isShowing()) tick(); }
        void say (const juce::String&);
        void showMenu();
        void layoutStrips();
        void slice (int divisions, float sensitivity, bool commit);
        juce::String status() const;

        template <class T, class... Args> T& add (Args&&... args)
        {
            auto* c = new T (std::forward<Args> (args)...);
            pieces.add (c);
            addAndMakeVisible (c);
            return *c;
        }

        Shared shared;
        juce::OwnedArray<juce::Component> pieces;
        Animal animal;
        WaveView wave;
        KeyMap map;
        EnvView envelope;
        FilterView filter;
        LfoView lfoView;
        std::vector<juce::Component*> quickStrip, sliceStrip, zoneStrip, voiceStrip, loopFields;
        std::vector<Knob*> envKnobs[3], lfoKnobs[2];
        std::vector<Push*> envTabs, lfoTabs;
        Choice *articulation = nullptr, *lfoShapes[2] {}, *lfoNotes[2] {}, *lfoTriggers[2] {};
        Toggle* lfoSyncs[2] {};
        Push *quickTab = nullptr, *mapTab = nullptr, *openButton = nullptr;
        int env = 0, lfoShown = 0;
        float drawnSum = -1;
        bool dropping = false, wasQuick = true, wasSlicing = false;
        juce::Array<juce::File> lastImport;
        Chameleon::ImportResult lastResult;
        juce::String message, lastStatus;
        juce::uint32 until = 0;
        std::unique_ptr<juce::FileChooser> chooser;
        te::Plugin::Ptr keep;
    };
}
