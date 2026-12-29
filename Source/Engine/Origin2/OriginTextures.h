#pragma once

#include "../Granite/GraniteEngine.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

/*
    El audio del que salen los granos de ORIGIN 2. Las ocho primeras texturas de fábrica se hacen con cuentas propias la primera vez que se
    piden; las dos últimas son grabaciones libres. Sin JUCE.
*/
namespace valley::origin2
{
    struct Texture
    {
        std::string id, name;
        std::unique_ptr<granite::Sound> sound;                  // a cinco frecuencias, para subir octavas sin aliasing
        float rootHz = 130.8127827f;                            // el tono con el que suena tal cual
        float gain = 1;                                         // lo que hay que subirla para que suene como una tabla

        /** El tono de una grabación, o 0 si no lo tiene claro: el retardo con el que más se parece a sí misma, en sus tres trozos más fuertes. */
        static float findRoot (const std::vector<float>& left, const std::vector<float>& right, double sampleRate);
        /** rootHz 0: sin tono claro; se toca como si fuera un C3. */
        static std::unique_ptr<Texture> make (std::string id, std::string name, std::vector<float> left, std::vector<float> right, double sampleRate, float rootHz);
    };

    struct Textures
    {
        static int count();
        static const char* id (int index);
        static const char* name (int index);
        static int indexOf (const std::string& id);             // −1 si no está
        static std::shared_ptr<const Texture> get (int index);  // no llamar desde el hilo de audio
        static bool isReady (int index);                        // no espera a nadie
        /** Las dos últimas son grabaciones (Resources/Origin/Samples): quien usa el motor dice de dónde se leen, antes de pedir ninguna. */
        using Recording = std::function<bool (const std::string& id, std::vector<float>& left, std::vector<float>& right, double& sampleRate)>;
        static void setRecordings (Recording);
    };
}
