#pragma once

#include "Engine/AudioEngine.h"
#include "Engine/Effects/Effects.h"
#include "UI/Widgets.h"

namespace valley
{
    /** El menú de añadir un efecto: los de Valley por familias, y los VST3 por fabricante. Llama a la que toque con lo elegido. */
    void showEffectMenu (AudioEngine&, juce::Component& target, std::function<void (const juce::String& xmlType)> native, std::function<void (const juce::PluginDescription&)> external);
    /** La vista de Estuario, para ponerla en otro sitio; nada si el efecto es otro. */
    std::unique_ptr<juce::Component> createEstuarioView (AudioEngine&, fx::Effect&);
    /** El mando que mueve uno de los controles genéricos (los de Estuario), o nada. */
    te::AutomatableParameter* genericParameterOf (juce::Component&);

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
        juce::TextButton addButton { valley::txt ("+ Effect") }, backButton;
        juce::TextButton compactButton { valley::txt ("Compact") };
        juce::TextButton motionButton { valley::txt ("Motion") };
        juce::Viewport viewport;
        juce::Component content;
        juce::OwnedArray<Box> boxes;
        juce::OwnedArray<juce::DocumentWindow> reverbs;
        void pruneWindows();

        void showAddMenu();
        te::PluginList* getTargetList();
        void layoutBoxes();
        void timerCallback() override;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DeviceRack)
    };
}
