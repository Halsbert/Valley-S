#pragma once

#include "Common.h"

#include <functional>

/*
    Instrumentos con cientos de mandos (Grillo; después Kickopotamus, Suricaja y Percuspín).

    Crear todos los mandos de Tracktion por si acaso haría pesada cada pista: Grillo tiene más de mil. Así que el
    instrumento solo dice cuáles podría tener, ordenados para un menú, y cada uno se crea la primera vez que se elige,
    se mueve grabando o aparece con su curva en un proyecto guardado.
*/
namespace valley
{
    class ParameterCatalogue
    {
    public:
        struct Entry
        {
            juce::String id;                // el del mando de Tracktion
            juce::String name;
            juce::StringArray path;         // en qué submenú va, desde fuera hacia dentro
            juce::String section;           // título dentro de ese submenú, si lleva
        };

        virtual ~ParameterCatalogue() = default;

        /** Todos los que hay ahora, en el orden del menú. */
        virtual std::vector<Entry> getCatalogue() const = 0;
        /** El mando con ese identificador; si todavía no está creado, lo crea. Nulo si no existe. */
        virtual te::AutomatableParameter* useParameter (const juce::String& id) = 0;

        /** Lo mismo, sin crearlo: nulo si todavía no existe. */
        virtual te::AutomatableParameter* findParameter (const juce::String& id) const = 0;

        /** Lo que hacen las ventanas de los instrumentos con un mando. Lo atiende AudioEngine. */
        enum class Gesture { begin, end, show };
        static inline std::function<void (te::AutomatableParameter&, Gesture)> onGesture;

        static void gesture (te::AutomatableParameter& p, Gesture g)    { if (onGesture) onGesture (p, g); }
    };
}
