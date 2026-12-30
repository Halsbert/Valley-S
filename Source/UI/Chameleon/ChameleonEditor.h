#pragma once

#include "ChameleonControls.h"
#include "Engine/Chameleon/ChameleonLibrary.h"

namespace valley::chameleon::ui
{
    /** La biblioteca: a la izquierda, las familias; a la derecha, los instrumentos. Un clic lo toca; si no está, lo baja. Arriba, cómo volver; abajo, un teclado para probar lo cargado. */
    class LibraryPanel  : public juce::Component, private juce::ListBoxModel
    {
    public:
        LibraryPanel (Shared&, std::function<void (const juce::File&)> load, std::function<void()> leave);
        void paint (juce::Graphics&) override;
        void resized() override;
        void tick();
        void refresh();
        int getNumShown() const                                 { return (int) shown.size(); }
        void pick (const juce::String& group)                   { chosen = group; refresh(); }
        const LibraryItem& getItem (int i) const                { return shown[(size_t) i]; }
        void press (int row);
        Library& getLibrary()                                   { return library; }
        Push& getBack()                                         { return back; }
        KeyMap& getKeys()                                       { return keys; }

    private:
        void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;
        int getNumRows() override                               { return (int) shown.size(); }
        void paintListBoxItem (int, juce::Graphics&, int, int, bool) override;
        juce::String getTooltipForRow (int) override;
        juce::String credits() const;
        void listBoxItemClicked (int, const juce::MouseEvent&) override;
        juce::String getNameForRow (int row) override           { return juce::isPositiveAndBelow (row, (int) shown.size()) ? shown[(size_t) row].name : juce::String(); }
        Shared& shared;
        std::function<void (const juce::File&)> load;
        std::function<void()> leave;
        Push back;
        KeyMap keys;
        juce::String loaded;
        Library library;
        juce::ListBox list;
        juce::TextEditor search;
        juce::OwnedArray<Push> buttons;
        std::vector<LibraryItem> shown;
        juce::String chosen { "All" }, playing;
        std::shared_ptr<Library::Download> last;                // lo último pedido: al llegar, suena
        double seen = -1;
    };

    /** La ventana entera, a tamaño fijo: el editor la escala. */
    class Canvas  : public juce::Component, public AudioDropTarget, public juce::FileDragAndDropTarget, private juce::Timer
    {
    public:
        static constexpr int width = 1200, height = 786;
        Canvas (AudioEngine&, Chameleon&);

        void paint (juce::Graphics&) override;
        void resized() override;
        bool keyPressed (const juce::KeyPress&) override;
        /** También lo que se toca en cualquiera de sus piezas: lo que se está tocando es lo que tiene que sonar con el teclado. */
        void mouseDown (const juce::MouseEvent& e) override     { if (e.eventComponent == this) grabKeyboardFocus(); shared.reach(); }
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
        LibraryPanel& getLibrary()                              { return library; }
        void showLibrary (bool);
        bool isLibraryShown() const                             { return library.isVisible(); }
        /** Abre un SFZ, un .chameleon o una carpeta. */
        void openFile (const juce::File&);
        juce::String getMessage() const                         { return message; }

    private:
        void timerCallback() override                           { if (isShowing()) tick(); }
        void say (const juce::String&);
        void showMenu();
        void layoutStrips();
        void slice (int divisions, float sensitivity, bool commit);
        juce::String status() const;
        juce::String whyStill (int source, const juce::String& name) const;
        void playMiddle();
        int stripTop() const                                    { return wasQuick ? stripBottom - 60 : stripBottom - 106; }
        static constexpr int stripBottom = 464;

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
        LibraryPanel library;
        std::vector<juce::Component*> quickStrip, sliceStrip, mapStrip, zoneStrip, voiceStrip;
        std::vector<Knob*> envKnobs[3], lfoKnobs[2];
        std::vector<Push*> envTabs, lfoTabs;
        Choice *articulation = nullptr, *switches = nullptr, *lfoShapes[2] {}, *lfoNotes[2] {}, *lfoTriggers[2] {};
        Toggle* lfoSyncs[2] {};
        Push *quickTab = nullptr, *mapTab = nullptr, *openButton = nullptr, *libraryButton = nullptr;
        int env = 0, lfoShown = 0;
        float drawnSum = -1;
        bool dropping = false, wasQuick = true, wasSlicing = false, toHear = false;     // toHear: al acabar de cargarse, que suene
        juce::Array<juce::File> lastImport;
        Chameleon::ImportResult lastResult;
        juce::String message, lastStatus;
        juce::uint32 until = 0;
        std::unique_ptr<juce::FileChooser> chooser;
        te::Plugin::Ptr keep;
    };
}
