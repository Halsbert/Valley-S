#pragma once

#include "OriginEngine.h"

/*
    Variaciones de un sonido de ORIGIN. Sin JUCE.

    Salen siempre del mismo sonido de partida: con el mismo, la misma cantidad, los mismos candados y la misma semilla sale lo mismo, en cualquier ordenador.
    El azar de cada mando sale de la semilla y de su id, así que poner un candado no cambia lo que les pasa a los demás.
    Cada una se toca un momento (sin que se oiga) para que ninguna salga muda ni mucho más fuerte que el original.
*/
namespace valley::origin2
{
    enum Lock : unsigned { lockSources = 1, lockFilters = 2, lockModulation = 4, lockEffects = 8, lockSub = 16, lockTuning = 32, lockLevel = 64 };
    inline constexpr int numLocks = 7;
    inline constexpr const char* lockNames[] = { "Sources", "Filters", "Modulation", "Effects", "Sub", "Tuning", "Level" };

    struct Recipe
    {
        uint32_t seed = 1;
        float amount = 30;                                      // %
        unsigned locks = lockSub | lockTuning | lockLevel;
    };

    struct Sound
    {
        std::array<float, numParams> params {};
        std::array<int, numOscs> tables {};
        std::array<const Texture*, numOscs> textures {};        // no se tocan
        std::array<LfoCurve, numLfos> curves;                   // tampoco
        std::array<FilterDrawing, numFilters> drawings { FilterDrawing::initial(), FilterDrawing::initial() };
    };

    /** A qué candados responde un mando de ese sonido: 0, si no se varía nunca. */
    unsigned locksOf (int index, const Sound&);
    /** Las cuentas, sin tocar nada. strength: de 0 a 1, cuánto de la receta. */
    Sound shuffle (const Sound& base, const Recipe&, float strength = 1);
    /** Lo más fuerte que suena un Do de medio segundo, en LUFS de 400 ms. Tarda: fuera del hilo de audio. */
    float loudnessOf (const Sound&);
    /** La variación, ya comprobada: si se aleja demasiado en volumen, con menos cantidad; y sin el candado Level, con Output ajustado para que suene igual de fuerte. */
    Sound variation (const Sound& base, const Recipe&);
}
