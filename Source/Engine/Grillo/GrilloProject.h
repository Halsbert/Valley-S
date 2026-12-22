#pragma once

#include "GrilloEngine.h"
#include "../Kick/KickJson.h"

#include <functional>

// De los proyectos de Grillo (el mismo JSON que usa el HTML) a los datos que toca el motor.
// Se usa fuera del hilo de audio.
namespace valley::grillo
{
    namespace json = valley::kick::json;

    /** El JSON como texto (los números, con todos sus decimales). */
    std::string toText (const json::Value&);

    class Compiler
    {
    public:
        /** Devuelve la muestra con ese id, o nada si no está. */
        using SampleFinder = std::function<SamplePtr (const std::string&)>;

        explicit Compiler (double sampleRate)           : sr (sampleRate) {}

        /** track -1: el máster. Recuerda qué efectos tiene ya el motor, para que sigan sonando en vez de empezar de cero. */
        std::unique_ptr<Sound> sound (int track, const json::Value&, const SampleFinder&, std::string* scriptError = nullptr);
        static std::unique_ptr<Pattern> pattern (const json::Value&);
        /** Del proyecto entero o solo de sus ajustes generales (tempo, swing, cadena…). */
        static Engine::Global global (const json::Value&);

    private:
        struct Present { int id, type; };

        double sr;
        std::array<std::vector<Present>, numTracks + 1> present;
    };
}
