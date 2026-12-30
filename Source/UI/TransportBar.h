#pragma once
#include "UI/ShellColours.h"

#include "Engine/AudioEngine.h"
#include "UI/Icons.h"

namespace valley
{
    /**
        Barra de control (debajo de los menús): paneles que se ven (inspector, navegador, editor),
        transporte con iconos, pantalla LCD (posición, tiempo, BPM y compás), metrónomo y claqueta,
        automatización, vúmetro del máster y audio.
    */
    class TransportBar  : public juce::Component,
                          private juce::Timer
    {
    public:
        explicit TransportBar (AudioEngine&);
        ~TransportBar() override;

        void paint (juce::Graphics&) override;
        void resized() override;

        /** Refresca todo tras abrir o crear un proyecto. */
        void refreshFromProject();

        /** Menú de opciones de grabación (también va en el menú «Grabar»). */
        juce::PopupMenu getRecordMenu();
        juce::PopupMenu getMetronomeMenu();
        void handleRecordMenu (int result);

        /** Paneles: qué se ve (MainComponent los muestra u oculta). */
        void setPanelStates (bool inspector, bool browser, bool editor);
        std::function<void()> onToggleInspector, onToggleBrowser, onToggleEditor, onAudioSettings, onShowMixer, onToggleComputerKeyboard;

        struct Lcd;
        struct MasterMeter;

    private:
        AudioEngine& audio;

        Icons::IconButton inspectorButton { "inspector", valley::txt ("Inspector") },
                          browserButton   { "browser", valley::txt ("Browser") },
                          editorButton    { "editor", valley::txt ("Lower Panel · Devices and Editors") },
                          toStartButton   { "start", valley::txt ("Go to Start (Enter)") },
                          rewindButton    { "rew", valley::txt ("Back One Bar") },
                          forwardButton   { "ff", valley::txt ("Forward One Bar") },
                          stopButton      { "stop", valley::txt ("Stop (Press Again to Return to Start)"), ShellColours::text, ShellColours::text },
                          playButton      { "play", valley::txt ("Play (Space)"), ShellColours::play, ShellColours::play },
                          recordButton    { "rec", valley::txt ("Record on Selected Track (R)"), ShellColours::record, ShellColours::record },
                          recordOptions   { "chev", valley::txt ("Recording mode, count-in, quantization and input") },
                          cycleButton     { "cycle", valley::txt ("Cycle (C). Drag the upper ruler to set the loop region.") },
                          metronomeButton { "metro", valley::txt ("Metronome (K)") },
                          automationButton { "auto", valley::txt ("Automation Mode (Shift+A)"), ShellColours::accentAlt },
                          mixerButton     { "mixer", valley::txt ("Mixer") },
                          keyboardButton  { "typing", valley::txt ("Play with Computer Keyboard (M)") },
                          midiLed         { "midi", valley::txt ("Lights up on incoming MIDI notes. Select keyboards in Audio Settings."), ShellColours::play };
        juce::TextButton countInButton { "1 2 3 4" }, audioButton;
        std::unique_ptr<Lcd> lcd;
        std::unique_ptr<MasterMeter> meter;
        int separatorX = 0;

        void timerCallback() override;
        void updateStates();
        void moveBars (int bars);

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TransportBar)
    };
}
