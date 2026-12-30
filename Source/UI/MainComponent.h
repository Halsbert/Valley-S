#pragma once
#include "UI/ShellColours.h"

#include "Engine/AudioEngine.h"
#include "Engine/Benchmark.h"
#include "UI/ValleyLookAndFeel.h"
#include "UI/TransportBar.h"
#include "UI/TrackArea.h"
#include "UI/DevicePanel.h"
#include "UI/Panels.h"

namespace valley
{
    /**
        Ventana principal de Valley S.

        +------------------------------------------------+
        |  Transporte (arriba)                           |
        +------------------------------------------------+
        |  Pistas + timeline (centro)                    |
        +------------------------------------------------+
        |  Instrumento / efectos + teclado (abajo)       |
        +------------------------------------------------+
    */
    class MainComponent  : public juce::Component,
                           public juce::MenuBarModel,
                           private juce::FocusChangeListener,
                           private juce::Timer
    {
    public:
        explicit MainComponent (AudioEngine&);
        ~MainComponent() override;

        void paint (juce::Graphics&) override;
        void resized() override;
        bool keyPressed (const juce::KeyPress&) override;
        void mouseDown (const juce::MouseEvent&) override;

        /** Pregunta si hay cambios sin guardar y, si se acepta, ejecuta la acción. */
        void confirmDiscardChanges (std::function<void()> action);

        // Menús (Archivo, Edición, Pista...)
        juce::StringArray getMenuBarNames() override;
        juce::PopupMenu getMenuForIndex (int index, const juce::String& name) override;
        void menuItemSelected (int itemID, int topLevelMenuIndex) override;

    private:
        bool unfrozenNoticeOpen = false;   // aviso «Pista descongelada» abierto
        AudioEngine& audio;
        ValleyLookAndFeel lookAndFeel, shellLook { true };
        juce::TooltipWindow tooltips { this, 600 };

        TransportBar transportBar;
        TrackArea trackArea;
        DevicePanel devicePanel;
        InspectorPanel inspector;
        BrowserPanel browser;
        StatusBar statusBar;
        std::unique_ptr<MenuStrip> menuStrip;
        bool showInspector = true, showBrowser = true, showEditor = true;
        bool preferBrowser = false;
        void applyWorkspace (bool mixing);
        void updatePanels();

        std::unique_ptr<juce::FileChooser> chooser;

        // Bordes arrastrables entre zonas (con la flecha doble de cambiar tamaño)
        struct Divider  : public juce::Component
        {
            std::function<void (int)> onDrag;
            std::function<void()> onDragEnd;
            bool vertical = false;   // true: borde vertical (se arrastra a izquierda/derecha)
            int start = 0;
            bool over = false;
            explicit Divider (bool isVertical = false)  : vertical (isVertical)
            {
                setMouseCursor (vertical ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::UpDownResizeCursor);
            }
            void paint (juce::Graphics& g) override
            {
                g.fillAll (ShellColours::background);
                g.setColour (over || isMouseButtonDown() ? ShellColours::accent.withAlpha (0.7f) : ShellColours::line);
                if (vertical)  g.fillRect (getWidth() / 2, 0, 1, getHeight());
                else           g.fillRect (0, getHeight() / 2, getWidth(), 1);
            }
            void mouseEnter (const juce::MouseEvent&) override  { over = true; repaint(); }
            void mouseExit (const juce::MouseEvent&) override   { over = false; repaint(); }
            void mouseDown (const juce::MouseEvent& e) override { start = vertical ? e.getScreenX() : e.getScreenY(); repaint(); }
            void mouseUp (const juce::MouseEvent&) override     { repaint(); if (onDragEnd) onDragEnd(); }
            void mouseDrag (const juce::MouseEvent& e) override
            {
                const int p = vertical ? e.getScreenX() : e.getScreenY();
                if (onDrag) onDrag (p - start);
                start = p;
            }
        };
        Divider divider, inspectorDivider { true }, browserDivider { true };
        int bottomHeight = 300, inspectorWidth = 236, browserWidth = 252;
        void saveLayout();
        void showShortcuts();
        std::unique_ptr<Benchmark> benchmark;
        std::unique_ptr<juce::AlertWindow> benchmarkProgress;
        juce::File benchmarkReturnFile;

    public:
        /** Prueba de rendimiento (Ayuda → Prueba de rendimiento). Sin askFirst empieza sin preguntar;
            con onDone, al acabar se le pasa el informe en vez de enseñarlo. */
        void runBenchmark (bool askFirst, std::function<void (const juce::String&)> onDone);

        /** Pantalla completa (F11). */
        void toggleFullScreen();
        bool isFullScreen() const;
    private:
        bool fullScreen = false, wasMaximised = false;
        juce::Rectangle<int> windowedBounds;

        enum class ActiveArea { tracks, pianoRoll };
        ActiveArea activeArea = ActiveArea::tracks;

        void newProject();
        void openProject();
        void saveProject();
        void importAudio();
        void saveProjectAs();
        void onProjectChanged();
        void showSaveResult (bool ok);
        void timerCallback() override;
        void globalFocusChanged (juce::Component*) override;
        void focusKeyboard();

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
    };
}
