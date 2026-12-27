#pragma once

#include "Engine/AudioEngine.h"
#include "UI/PianoRoll.h"
#include "UI/AudioClipEditor.h"
#include "UI/DeviceRack.h"
#include "UI/MixerView.h"

namespace valley
{
    /**
        Franja inferior (estilo Ableton), con pestañas:
        - Dispositivos: el instrumento y los efectos de la pista seleccionada (o del máster).
        - Mezclador: todas las pistas en columnas y el máster.
        - Piano roll: el editor de notas del clip abierto.
        - Clip de audio: warp, tono y envolventes del clip de audio abierto.
        Debajo, siempre visible, el teclado para tocar con el ratón o el teclado del ordenador.
    */
    class DevicePanel  : public juce::Component,
                         private juce::Timer
    {
    public:
        explicit DevicePanel (AudioEngine&);
        ~DevicePanel() override;

        void rebuild();

        void paint (juce::Graphics&) override;
        void resized() override;

        juce::MidiKeyboardComponent& getKeyboard()     { return keyboard; }

        /** Cambia la octava del teclado del ordenador (Z / X, como en Logic). */
        void shiftOctave (int delta);

        /** Tocar con el teclado del ordenador, en esta ventana y en las de los instrumentos. Se recuerda entre sesiones. */
        void setComputerKeyboardOn (bool);
        static bool isComputerKeyboardOn();

        void showPianoRoll (te::MidiClip*);
        void showAudioClip (te::WaveAudioClip*);
        void showInstrument();
        void showMixer();
        /** Dispositivos de la pista seleccionada, o del máster. */
        void showDevices (bool master);
        bool isMixerVisible() const         { return tab == Tab::mixer; }
        DeviceRack& getDeviceRack()         { return rack; }
        MixerView& getMixer()               { return mixer; }
        bool isPianoRollVisible() const     { return tab == Tab::pianoRoll; }
        bool isEditorVisible() const        { return tab != Tab::instrument; }
        PianoRoll& getPianoRoll()           { return pianoRoll; }
        AudioClipEditor& getAudioClipEditor() { return audioClipEditor; }

        /** Se llama al cambiar de pestaña (la ventana ajusta la altura del panel). */
        std::function<void()> onTabChanged;

    private:
        AudioEngine& audio;

        juce::Label octaveLabel;
        juce::TextButton octaveDown { "-" }, octaveUp { "+" };
        juce::MidiKeyboardComponent keyboard;
        juce::TextButton instrumentTab { valley::txt ("Dispositivos") }, mixerTab { valley::txt ("Mezclador") },
                         pianoRollTab { valley::txt ("Piano roll") }, audioClipTab { valley::txt ("Clip de audio") };
        PianoRoll pianoRoll;
        AudioClipEditor audioClipEditor;
        DeviceRack rack;
        MixerView mixer;
        enum class Tab { instrument, mixer, pianoRoll, audioClip };
        Tab tab = Tab::instrument;
        bool pianoRollVisible = false;   // (compatibilidad)

        void updateTabs();
        juce::Rectangle<int> getContentArea() const;
        int baseOctave = 5;

        void updateOctaveLabel();
        void timerCallback() override;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DevicePanel)
    };
}
