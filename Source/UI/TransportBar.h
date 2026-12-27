#pragma once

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
                          browserButton   { "browser", valley::txt ("Navegador") },
                          editorButton    { "editor", valley::txt ("Panel inferior: dispositivos y editores") },
                          toStartButton   { "start", valley::txt ("Ir al inicio (Enter)") },
                          rewindButton    { "rew", valley::txt ("Un compás atrás") },
                          forwardButton   { "ff", valley::txt ("Un compás adelante") },
                          stopButton      { "stop", valley::txt ("Parar (si ya está parado, vuelve al inicio)"), Colours::text, Colours::text },
                          playButton      { "play", valley::txt ("Reproducir (barra espaciadora)"), Colours::play, Colours::play },
                          recordButton    { "rec", valley::txt ("Grabar en la pista seleccionada (R)"), Colours::record, Colours::record },
                          recordOptions   { "chev", valley::txt ("Modo de grabación, cuenta atrás, cuantización y entrada") },
                          cycleButton     { "cycle", valley::txt ("Ciclo (C). Arrastra en la parte alta de la regla para marcarlo.") },
                          metronomeButton { "metro", valley::txt ("Metrónomo (K)") },
                          automationButton { "auto", valley::txt ("Modo automatización (Mayús+A)"), Colours::accentAlt },
                          mixerButton     { "mixer", valley::txt ("Mezclador") },
                          keyboardButton  { "typing", valley::txt ("Tocar con el teclado del ordenador (M)") },
                          midiLed         { "midi", valley::txt ("Se enciende al llegar notas de un teclado MIDI (los teclados se eligen en Audio)"), Colours::play };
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
