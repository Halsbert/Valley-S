#pragma once

#include "Engine/AudioEngine.h"
#include "UI/Widgets.h"

namespace valley
{
    /**
        Fila de dispositivos de una pista (o del máster), como la vista de dispositivos
        de Ableton: el instrumento y, detrás, sus efectos. Cada efecto se puede apagar,
        mover a izquierda o derecha y quitar; «+ Efecto» añade uno nuevo antes del fader.
    */
    class DeviceRack  : public juce::Component,
                        private juce::Timer
    {
    public:
        explicit DeviceRack (AudioEngine&, juce::MidiKeyboardComponent* computerKeyboard = nullptr);
        ~DeviceRack() override;

        /** Muestra la pista seleccionada (por defecto) o los efectos del máster. */
        void showMaster (bool);
        bool isShowingMaster() const    { return master; }

        void rebuild();
        /** Suelta todo (antes de cerrar el proyecto). */
        void clear();

        void paint (juce::Graphics&) override;
        void resized() override;

        struct Box;
        /** Menú para cambiar el instrumento de la pista seleccionada. */
        void showInstrumentMenu (juce::Component& target);
        /** Menú «+ Efecto» junto a otro control (el inspector). */
        void showAddMenuAt (juce::Component& target);

    private:
        AudioEngine& audio;
        juce::MidiKeyboardComponent* computerKeyboard;
        bool master = false;

        juce::Label header;
        juce::TextButton addButton { valley::txt ("+ Efecto") }, backButton;
        juce::TextButton compactButton { valley::txt ("Compacto") };
        juce::TextButton motionButton { valley::txt ("Movimiento") };
        juce::Viewport viewport;
        juce::Component content;
        juce::OwnedArray<Box> boxes;
        juce::OwnedArray<Box> floatingInstruments;
        juce::OwnedArray<juce::DocumentWindow> reverbs;
        void pruneFloatingInstruments();

        void showAddMenu();
        te::PluginList* getTargetList();
        void layoutBoxes();
        void timerCallback() override;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DeviceRack)
    };
}
