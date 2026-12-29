#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

/*
    El instrumento de Chameleon: las muestras y las zonas del teclado en las que suena cada una. Sin JUCE.

    Un mapa no cambia nunca: al tocar algo se hace otro y se cambia entero (Chameleon.cpp). La vista rápida es también un mapa, de una
    zona, o de una por corte: el motor no sabe de vistas.
*/
namespace valley::chameleon
{
    /** Una muestra lista para tocar. Las de 16 bits se quedan en 16 bits: una librería ocupa la mitad. */
    struct Sample
    {
        static constexpr int pad = 16, maxLevels = 6;           // ceros a cada lado, para que el interpolador no tenga que mirar
        /** La muestra a mitad, cuarta… de frecuencia, para subirla octavas sin que chille. */
        struct Level
        {
            std::vector<int16_t> narrow[2];
            std::vector<float> wide[2];
            int length = 0;
        };
        std::vector<Level> levels;
        bool stereo = false, narrow = false;
        int length = 0;
        double rate = 48000.0;
        float peak = 0;
        mutable std::atomic<int> inUse { 0 };                   // voces que la están leyendo: el audio la apunta y nadie la borra antes

        double seconds() const                  { return length / rate; }
        size_t bytes() const;
        /** El valor de una muestra, para dibujar y medir. */
        float at (int channel, int i) const;

        /** right vacío: mono. sixteen: el original era de 16 bits. levels: cuántas octavas podrá subir limpia. */
        static std::shared_ptr<Sample> make (const std::vector<float>& left, const std::vector<float>& right, double rate, bool sixteen, int levels);
        /** Las octavas que hacen falta para subir esos semitonos. */
        static int levelsFor (double semitones, double rate);
    };

    enum class Loop { off, forward, alternate, sustain };       // sustain: mientras se aguanta la nota; al soltar, sigue hasta el final
    enum class Trigger { attack, release, first, legato };

    struct Zone
    {
        int sample = -1;
        int lowKey = 0, highKey = 127, root = 60;
        int lowVel = 1, highVel = 127;
        int fadeLowVel = 0, fadeHighVel = 0;                    // hasta dónde se cruza con la capa de al lado
        int fadeLowKey = 0, fadeHighKey = 0;
        float tune = 0;                                         // cents
        float keyTrack = 100;                                   // cents por tecla; 0: siempre igual
        float gain = 0, pan = 0;                                // dB; −100 a 100
        float velTrack = 100;
        int start = 0, end = 0;                                 // en muestras; end 0: hasta el final
        Loop loop = Loop::off;
        int loopStart = 0, loopEnd = 0;                         // el final no entra; 0: el de la muestra
        int crossfade = 0;                                      // en muestras
        bool reverse = false, oneShot = false;
        int group = 0, offBy = 0;                               // al tocar un sonido del grupo offBy, este se calla
        int seqPosition = 1, seqLength = 1;                     // tomas alternas
        float lowRandom = 0, highRandom = 1;
        Trigger trigger = Trigger::attack;
        float fall = 0;                                         // los de soltar: dB menos por cada segundo que se ha aguantado la nota
        int switchKey = -1;                                     // suena solo si la última tecla de cambio ha sido esta
        float attack = -1, hold = -1, decay = -1, sustain = -1, release = -1;  // en ms y de 0 a 1; negativo: los del instrumento

        bool operator== (const Zone&) const = default;
        bool plays (int key, int velocity) const    { return key >= lowKey && key <= highKey && velocity >= lowVel && velocity <= highVel; }
    };

    /** Las teclas que cambian de articulación, y la que está puesta al empezar. −1: no hay. */
    struct Switches
    {
        int low = -1, high = -1, start = -1;
        bool operator== (const Switches&) const = default;
    };

    struct Map
    {
        Switches switches;
        std::vector<std::shared_ptr<const Sample>> samples;     // vacía: no está, o aún se está leyendo
        std::vector<Zone> zones;                                // ya con el principio, el final y el bucle dentro de la muestra
        std::vector<int> firstOf, byKey;                        // las zonas de la tecla k: byKey[firstOf[k] … firstOf[k + 1])
        std::vector<float> blend;                               // por zona: cuánto se parecen los dos lados del cruce del bucle (−1 a 1)
        mutable std::vector<unsigned> turns;                    // por zona: cuántas veces le ha tocado. Solo del hilo de audio

        static std::shared_ptr<const Map> make (std::vector<std::shared_ptr<const Sample>>, std::vector<Zone>, Switches = {});
    };
}
