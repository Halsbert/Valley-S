#pragma once

#include "Engine/AudioEngine.h"
#include "UI/PianoRoll.h"
#include "UI/AudioClipEditor.h"

namespace valley
{
    /**
        Franja inferior (estilo Ableton), con dos pestañas:
        - Instrumento: los controles del instrumento de la pista seleccionada.
        - Piano roll: el editor de notas del clip abierto.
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

        void showPianoRoll (te::MidiClip*);
        void showAudioClip (te::WaveAudioClip*);
        void showInstrument();
        bool isPianoRollVisible() const     { return tab == Tab::pianoRoll; }
        bool isEditorVisible() const        { return tab != Tab::instrument; }
        PianoRoll& getPianoRoll()           { return pianoRoll; }
        AudioClipEditor& getAudioClipEditor() { return audioClipEditor; }

        /** Se llama al cambiar de pestaña (la ventana ajusta la altura del panel). */
        std::function<void()> onTabChanged;

    private:
        AudioEngine& audio;

        struct Knob;
        juce::OwnedArray<Knob> knobs;
        juce::Label titleLabel, octaveLabel;
        juce::TextButton octaveDown { "-" }, octaveUp { "+" };
        juce::MidiKeyboardComponent keyboard;
        juce::TextButton instrumentTab { valley::txt ("Instrumento") }, pianoRollTab { valley::txt ("Piano roll") },
                         audioClipTab { valley::txt ("Clip de audio") };
        PianoRoll pianoRoll;
        AudioClipEditor audioClipEditor;
        enum class Tab { instrument, pianoRoll, audioClip };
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
