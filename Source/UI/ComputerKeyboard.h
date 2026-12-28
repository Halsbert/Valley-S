#pragma once

#include "Common.h"

/*
    Tocar con el teclado del ordenador (se enciende y se apaga en la barra de arriba o con la M, como en Ableton).

    En la ventana principal lo hace el teclado de abajo (DevicePanel). Las ventanas de los instrumentos lo usan a
    través de esto: así suena lo mismo, en la pista seleccionada, se haga clic donde se haga clic. Todo en el hilo
    de la interfaz.
*/
namespace valley
{
    class AudioEngine;

    /** Un mensaje MIDI por el mismo camino que el teclado de pantalla: a la pista elegida, y se graba. Está en AudioEngine.cpp. */
    void sendLiveMidi (AudioEngine&, const juce::MidiMessage&);

    /** Pulsa una tecla en la ventana principal: así reproducir, deshacer, rehacer y guardar hacen lo de siempre.
        Algo después, no ahora mismo: al deshacer puede desaparecer el instrumento, y con él su ventana. */
    inline void pressInValley (const juce::KeyPress& key)
    {
        juce::MessageManager::callAsync ([key]
        {
            auto& desktop = juce::Desktop::getInstance();

            for (int i = desktop.getNumComponents(); --i >= 0;)
                if (auto* w = dynamic_cast<juce::DocumentWindow*> (desktop.getComponent (i)); w != nullptr && w->getName().startsWith ("Valley S"))
                    if (auto* content = w->getContentComponent())
                        content->keyPressed (key);
        });
    }

    struct ComputerKeyboard
    {
        static constexpr int numKeys = 17;   // A W S E D F T G Y H U J K O L P ; : del Do al Mi de la octava siguiente

        juce::MidiKeyboardComponent* component = nullptr;   // el de abajo; lo pone y lo quita DevicePanel
        juce::MidiKeyboardState* state = nullptr;
        std::function<void (int)> shiftOctave;
        bool on = true;
        int baseOctave = 5;

        static ComputerKeyboard& get()   { static ComputerKeyboard k; return k; }

        /** Una tecla de una página web: su orden en la lista de arriba. */
        void key (int index, bool down)
        {
            if (! juce::isPositiveAndBelow (index, numKeys))
                return;

            auto& note = held[(size_t) index];

            if (note >= 0 && state != nullptr)
                state->noteOff (1, note, 0.0f);

            note = -1;

            if (down && on && state != nullptr)
            {
                note = juce::jlimit (0, 127, 12 * baseOctave + index);
                state->noteOn (1, note, 1.0f);
            }
        }

        /** Suelta lo que se estuviera tocando (al apagarlo, al cambiar de ventana...). */
        void release()
        {
            for (int i = 0; i < numKeys; ++i)
                key (i, false);

            if (component != nullptr)
                component->focusLost (juce::Component::focusChangedDirectly);
        }

        /** Desde una ventana normal (no web): true si la tecla era una nota. */
        bool keyPressed (const juce::KeyPress& k)
        {
            return canPlay() && component->keyPressed (k);
        }

        bool keyStateChanged (bool isKeyDown)
        {
            return canPlay() && component->keyStateChanged (isKeyDown);
        }

        static bool isTyping()
        {
            return dynamic_cast<juce::TextEditor*> (juce::Component::getCurrentlyFocusedComponent()) != nullptr;
        }

    private:
        std::array<int, numKeys> held = [] { std::array<int, numKeys> h; h.fill (-1); return h; }();

        bool canPlay() const
        {
            const auto mods = juce::ModifierKeys::getCurrentModifiers();
            return on && component != nullptr && ! isTyping() && ! mods.isCtrlDown() && ! mods.isAltDown() && ! mods.isCommandDown();
        }
    };
}
