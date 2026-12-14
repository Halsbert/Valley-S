#pragma once

#include "Engine/AudioEngine.h"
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
                           private juce::Timer
    {
    public:
        explicit MainComponent (AudioEngine&);
        ~MainComponent() override;

        void paint (juce::Graphics&) override;
        void resized() override;
        bool keyPressed (const juce::KeyPress&) override;

        /** Pregunta si hay cambios sin guardar y, si se acepta, ejecuta la acción. */
        void confirmDiscardChanges (std::function<void()> action);

        // Menús (Archivo, Edición, Pista...)
        juce::StringArray getMenuBarNames() override;
        juce::PopupMenu getMenuForIndex (int index, const juce::String& name) override;
        void menuItemSelected (int itemID, int topLevelMenuIndex) override;

    private:
        AudioEngine& audio;
        ValleyLookAndFeel lookAndFeel;
        juce::TooltipWindow tooltips { this, 600 };

        TransportBar transportBar;
        TrackArea trackArea;
        DevicePanel devicePanel;
        InspectorPanel inspector;
        BrowserPanel browser;
        StatusBar statusBar;
        std::unique_ptr<MenuStrip> menuStrip;
        bool showInspector = true, showBrowser = true, showEditor = true;
        void updatePanels();

        std::unique_ptr<juce::FileChooser> chooser;

        // Separador arrastrable entre las pistas y el panel inferior
        struct Divider  : public juce::Component
        {
            std::function<void (int)> onDrag;
            int startY = 0;
            Divider()   { setMouseCursor (juce::MouseCursor::UpDownResizeCursor); }
            void paint (juce::Graphics& g) override   { g.fillAll (Colours::outline); }
            void mouseDown (const juce::MouseEvent& e) override   { startY = e.getScreenY(); }
            void mouseDrag (const juce::MouseEvent& e) override   { if (onDrag) onDrag (e.getScreenY() - startY); startY = e.getScreenY(); }
        };
        Divider divider;
        int bottomHeight = 300;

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

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
    };
}
